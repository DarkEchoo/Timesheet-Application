#include "../WXTest/Records.h"
#include <chrono>
#include <iostream>
using namespace tg;
#define CHECK(condition) require((condition), "Failed: " #condition)
template <class F> void fails(F f) {
    bool failed = false;
    try {
        f();
    } catch (...) {
        failed = true;
    }
    CHECK(failed);
}
void sql(const string &path, const char *statement) {
    sqlite3 *raw = nullptr;
    CHECK(sqlite3_open(path.c_str(), &raw) == SQLITE_OK);
    CHECK(sqlite3_exec(raw, statement, nullptr, nullptr, nullptr) == SQLITE_OK);
    CHECK(sqlite3_close(raw) == SQLITE_OK);
}

void reports(const fs::path &folder) {
    Person p{1, "Example Person", "001", 9999};
    vector<Shift> shifts;
    for (int i = 0; i < 7; ++i)
        shifts.push_back({0,
                          "2027-01-0" + std::to_string(i + 3),
                          "=1+1",
                          30,
                          {{"A", "Test", 420, 930}},
                          i == 0 ? 2500 : 3000});
    std::reverse(shifts.begin(), shifts.end());
    shifts.push_back({0, "2027-01-10", "200", 0, {{"B", "Rounding", 420, 421}}, 1001});
    workbook((folder / "standard.xlsx").u8string(), p, shifts);
    workbook((folder / "admin.xlsx").u8string(), p, shifts, true);
    csvReport(folder / "hours.csv", shifts);
}

int main(int argc, char **argv) {
    if (argc == 2) {
        reports(fs::u8path(argv[1]));
        return 0;
    }
    CHECK(clockMinute("12:00 am") == 0 && clockMinute("12:00 PM") == 720);
    for (auto t : {"24:00", "1: 5", "00:15 pm", "11:60", "not time"})
        fails([&] { clockMinute(t); });
    for (auto d : {"2026-02-29", "2027-04-31", "2027-00-10"})
        fails([&] { Shift{0, d, "123", 0, {{"A", "", 10, 20}}}.check(); });
    Shift{0, "2028-02-29", "123", 0, {{"A", "", 10, 20}}}.check();
    fs::path folder =
        fs::temp_directory_path() /
        ("test-tg-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directory(folder);
    string path = (folder / "app.db").u8string();
    fails([&] { Store bad((folder / "missing" / "demo.db").u8string()); });
    int id;
    {
        Store db(path);
        CHECK(!db.configured());
        fails([&] { db.password("short"); });
        db.password("fictional123");
        id = db.person({0, "Alex Hill", "001", 2500});
        fails([&] { db.person({0, "Duplicate", "001", 10}); });
    }
    auto old = fs::current_path();
    fs::current_path(folder.parent_path());
    {
        Store db(path);
        CHECK(db.configured() && db.verify("fictional123") && !db.verify("wrong"));
        fails([&] { db.password("replacement"); });
        fails([&] { db.password("replacement", "bad-password"); });
        CHECK(db.verify("fictional123"));
        CHECK(db.people().size() == 1 && db.people()[0].id == "001");
        db.password("different-password", "fictional123");
        CHECK(!db.verify("fictional123") && db.verify("different-password"));
        std::cout << "Reopen, password, duplicate ID and bad path checks passed\n";
        CHECK(weekOf("2026-12-26") != weekOf("2026-12-27"));
        CHECK(weekOf("2027-01-02") == weekOf("2026-12-27"));
        Shift s{0,
                "2026-01-05",
                "100",
                30,
                {{"Job site A", "Test", 420, 660}, {"Job site B", "Other", 660, 930}}};
        db.transaction([&] { db.writeShift(id, s); });
        CHECK(db.shifts(id)[0].minutes() == 480);
        db.person({id, "Alex King", "002", 2400});
        CHECK(db.shifts(id)[0].stops.size() == 2);
        s.key = db.shifts(id)[0].key;
        s.lunch = 45;
        db.transaction([&] { db.writeShift(id, s); });
        CHECK(db.shifts(id)[0].minutes() == 465);
        CHECK(db.shifts(id)[0].cents == 2500);
        Shift adjacent{0, s.date, "Extra", 0, {{"Site", "", 929, 990}}};
        fails([&] { db.transaction([&] { db.writeShift(id, adjacent); }); });
        adjacent.stops[0].start = 930;
        db.transaction([&] { db.writeShift(id, adjacent); });
        CHECK(db.shifts(id).size() == 2 && db.shifts(id)[0].cents == 2400);
        db.erase(Store::Entry, db.shifts(id)[0].key);
        s.stops[0].end = 780;
        fails([&] { db.transaction([&] { db.writeShift(id, s); }); });
        CHECK(db.shifts(id)[0].minutes() == 465);
        std::ofstream(folder / "employees.txt") << "Sam Test,003,12.50\n";
        std::ofstream(folder / "Sam Test_Entries.csv")
            << "Date,Job Number,Locations,Descriptions,Time In,Time Out,Times,Lunch,Total Hours\n"
               "01/05/2026,123,Site A,\"Pull cable, test\",07:00 AM,11:00 AM,4,0.5,8\n"
               "01/05/2026,123,Site B,Check panel,11:00 AM,03:30 PM,4.5,,\n";
        CHECK(importFolder(db, folder) == 1);
        auto p = db.people().back();
        auto shifts = db.shifts(p.key);
        CHECK(shifts.size() == 1 && shifts[0].minutes() == 480 && shifts[0].stops.size() == 2 &&
              shifts[0].stops[1].place == "Site B");
        std::ofstream(folder / "employees.txt") << "Another User,023,12.5\nSam Test,003,12.50\n";
        fails([&] { importFolder(db, folder); });
        CHECK(db.people().size() == 2);
        fails([&] { importFolder(db, folder, true); });
        CHECK(db.people().size() == 2);
        std::ofstream(folder / "employees.txt") << "Another User,023,12.5\n";
        CHECK(importFolder(db, folder, true) == 1);
        CHECK(db.people().size() == 3);
        workbook((folder / "test.xlsx").u8string(), p, shifts);
        csvReport(folder / "test.csv", shifts);
        CHECK(fs::file_size(folder / "test.xlsx") > 1000 &&
              readLegacy(folder / "test.csv").at(0).minutes() == 480);
        const auto snap = db.backup();
        db.erase(Store::Employee, id);
        Store restored(snap);
        CHECK(restored.shifts(id).size() == 1 && restored.verify("different-password"));
        CHECK(db.shifts(id).empty() && db.shifts(p.key).size() == 1);
        std::cout << "Shift, date, rename, delete, import rollback, CSV and XLSX checks passed\n";
    }
    // Emulate the shipped 1.1.0 schema, then reopen twice.
    sql(path, "DROP TRIGGER snapshot_rate; ALTER TABLE shifts DROP COLUMN rate; PRAGMA user_version=0;");
    for (int i = 0; i < 2; ++i) {
        Store migrated(path);
        CHECK(migrated.verify("different-password"));
        CHECK(migrated.people().size() == 2);
        auto sam = migrated.people().back();
        CHECK(migrated.shifts(sam.key).at(0).cents == 1250);
        sam.cents = 3344;
        migrated.person(sam);
    }
    int backups = 0;
    for (auto &f : fs::directory_iterator(folder / "Backups"))
        if (f.path().filename().string().find("pre-upgrade-") == 0)
            ++backups;
    CHECK(backups == 1);
    sql(path, "PRAGMA user_version=99;");
    fails([&] { Store newer(path); });
    sql(path, "PRAGMA user_version=1; DELETE FROM admin;");
    fails([&] { Store damaged(path); });
    std::cout << "Upgrade, backup and damaged database checks passed\n";
    fs::current_path(old);
    fs::remove_all(folder);
}
