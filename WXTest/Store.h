#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <chrono>
#include <locale>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <iomanip>
#include <sqlite3.h>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>
#ifdef _WIN32
#include <windows.h>
#include <bcrypt.h>
#else
#include <openssl/evp.h>
#include <openssl/rand.h>
#endif

namespace tg {
using std::string;
using std::vector;
using Error = std::runtime_error;
inline void require(bool ok, const string &message) {
    if (!ok)
        throw Error(message);
}
inline string trim(string s) {
    auto pos = s.find_first_not_of(" \t\n\r");
    if (pos == string::npos)
        return {};
    return s.substr(pos, s.find_last_not_of(" \t\r\n") - pos + 1);
}
inline string decimal(double v) {
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out << std::fixed << std::setprecision(2) << v;
    return out.str();
}
inline int number(string s, int high) {
    s = trim(s);
    require(!s.empty() && s.size() <= 9 && s.find_first_not_of("0123456789") == string::npos,
            "Enter a whole number.");
    int v = std::stoi(s);
    require(v <= high, "The number is out of range.");
    return v;
}
inline double amount(string s) {
    s = trim(s);
    require(!s.empty() && s.size() <= 16 && s.find_first_not_of("0123456789.") == string::npos,
            "Enter a non-negative amount, for example 25.00.");
    std::istringstream in(s);
    in.imbue(std::locale::classic());
    double v = 0;
    in >> v;
    require(!in.fail() && in.eof() && std::isfinite(v) && v <= 1000000, "Enter a valid amount.");
    return v;
}
inline int clockMinute(string s) {
    s = trim(s);
    for (char &c : s)
        if (c >= 'a' && c <= 'z')
            c -= 32;
    string suffix = s.size() >= 2 ? s.substr(s.size() - 2) : "";
    bool twelve = suffix == "AM" || suffix == "PM";
    if (twelve)
        s = trim(s.substr(0, s.size() - 2));
    require(s.find_first_not_of("0123456789:") == string::npos, "Use HH:MM or HH:MM AM/PM.");
    auto i = s.find(':');
    require((i == 1 || i == 2) && s.size() == i + 3, "Use HH:MM or HH:MM AM/PM.");
    int h = number(s.substr(0, i), 23), m = number(s.substr(i + 1), 59);
    if (twelve) {
        require(h >= 1 && h <= 12, "Use hours 1 to 12 with AM or PM.");
        h = h % 12 + (suffix == "PM" ? 12 : 0);
    }
    return h * 60 + m;
}
inline string hm(int minute) {
    char s[32];
    std::snprintf(s, sizeof(s), "%02d:%02d", minute / 60, minute % 60);
    return s;
}
struct Person {
    int key = 0;
    string name, id;
    int cents = 0;
};
struct Stop {
    string place, note;
    int start, end;
};
struct Shift {
    int key = 0;
    string date, job;
    int lunch = 0;
    vector<Stop> stops;
    int cents = -1; // Wage at creation, never recomputed from the current profile.
    int gross() const {
        int n = 0;
        for (auto &s : stops)
            n += s.end - s.start;
        return n;
    }
    int minutes() const { return gross() - lunch; }
    void check(bool legacy = false) const {
        require(date.size() == 10 && date[4] == '-' && date[7] == '-' && !trim(job).empty() &&
                    date.find_first_not_of("0123456789-") == string::npos,
                "Choose a date and enter a job number or NA.");
        int y = number(date.substr(0, 4), 9999), m = number(date.substr(5, 2), 12),
            d = number(date.substr(8), 31);
        int days[] = {0, 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
        if (y % 4 == 0 && (y % 100 != 0 || y % 400 == 0))
            ++days[2];
        require(y >= 1900 && m && d && d <= days[m], "Check the date.");
        require(!stops.empty() && stops.size() <= 6, "Enter one to six locations.");
        for (size_t i = 0; i < stops.size(); ++i) {
            auto &s = stops[i];
            require(!trim(s.place).empty(), "Enter the location for each row.");
            require(s.start >= 0 && s.end > s.start && s.end < 1440,
                    "Each end time must be later on the same day.");
            for (size_t j = 0; j < i; ++j)
                require(s.start >= stops[j].end || s.end <= stops[j].start,
                        "Two locations overlap. Check the start and end times.");
        }
        require(lunch >= 0 && lunch < gross(), "Lunch must be shorter than the shift.");
        if (!legacy)
            require(gross() >= 300 ? lunch > 0 : lunch <= 30,
                    "Enter lunch in minutes. For five hours or more, include a break. For shorter shifts, "
                    "enter 0 to 30 minutes.");
    }
};

using Bytes = std::array<unsigned char, 32>;
inline Bytes randomSalt() {
    Bytes out{};
#ifdef _WIN32
    require(BCryptGenRandom(nullptr, out.data(), ULONG(out.size()), BCRYPT_USE_SYSTEM_PREFERRED_RNG) == 0,
            "Windows could not generate a salt.");
#else
    require(RAND_bytes(out.data(), out.size()) == 1, "Random source unavailable.");
#endif
    return out;
}
inline Bytes derive(const string &password, const Bytes &salt) {
    Bytes out{};
#ifdef _WIN32
    BCRYPT_ALG_HANDLE alg = nullptr;
    require(
        BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, BCRYPT_ALG_HANDLE_HMAC_FLAG) == 0,
        "Windows password service unavailable.");
    auto result =
        BCryptDeriveKeyPBKDF2(alg, (PUCHAR)password.data(), ULONG(password.size()), (PUCHAR)salt.data(),
                              ULONG(salt.size()), 600000, out.data(), ULONG(out.size()), 0);
    BCryptCloseAlgorithmProvider(alg, 0);
    require(result == 0, "Windows password operation failed.");
#else
    require(PKCS5_PBKDF2_HMAC(password.data(), password.size(), salt.data(), salt.size(), 600000,
                              EVP_sha256(), out.size(), out.data()) == 1,
            "Password operation failed.");
#endif
    return out;
}
struct Query {
    sqlite3_stmt *q = nullptr;
    sqlite3 *db;
    Query(sqlite3 *d, const char *sql) : db(d) {
        if (sqlite3_prepare_v2(db, sql, -1, &q, nullptr) != SQLITE_OK)
            throw Error(sqlite3_errmsg(db));
    }
    Query(const Query &) = delete;
    ~Query() { sqlite3_finalize(q); }
    void bind(int i, int v) { require(sqlite3_bind_int(q, i, v) == SQLITE_OK, "Could not bind number."); }
    void bind(int i, const string &v) {
        require(sqlite3_bind_text(q, i, v.c_str(), -1, SQLITE_TRANSIENT) == SQLITE_OK,
                "Could not bind text.");
    }
    void bind(int i, const Bytes &b) {
        require(sqlite3_bind_blob(q, i, b.data(), int(b.size()), SQLITE_TRANSIENT) == SQLITE_OK,
                "Could not bind credentials.");
    }
    bool step() {
        int r = sqlite3_step(q);
        if (r != SQLITE_ROW && r != SQLITE_DONE)
            throw Error(sqlite3_errmsg(db));
        return r == SQLITE_ROW;
    }
    int num(int i) { return sqlite3_column_int(q, i); }
    string str(int i) {
        auto s = sqlite3_column_text(q, i);
        return s ? (const char *)s : "";
    }
    Bytes bytes(int i) {
        Bytes a{};
        require(sqlite3_column_bytes(q, i) == int(a.size()), "Admin settings damaged. Restore a backup.");
        memcpy(a.data(), sqlite3_column_blob(q, i), a.size());
        return a;
    }
};
class Store {
    string filename;
    sqlite3 *db = nullptr;
    void exec(const char *sql) {
        if (sqlite3_exec(db, sql, nullptr, nullptr, nullptr) != SQLITE_OK)
            throw Error(sqlite3_errmsg(db));
    }

  public:
    Store(const Store &) = delete;
    explicit Store(const string &path) : filename(path) {
        try {
            if (sqlite3_open_v2(path.c_str(), &db, SQLITE_OPEN_CREATE | SQLITE_OPEN_READWRITE, nullptr) !=
                SQLITE_OK)
                throw Error("Cannot open the local database. Check folder permissions.");
            require(sqlite3_db_readonly(db, "main") == 0, "Database is read-only. Check folder permissions.");
            sqlite3_busy_timeout(db, 3000);
            exec("PRAGMA foreign_keys=ON; PRAGMA synchronous=FULL;");
            auto scalar = [&](const char *sql) {
                Query q(db, sql);
                require(q.step(), "Cannot read database metadata.");
                return q.num(0);
            };
            const int version = scalar("PRAGMA user_version");
            require(version <= 1, "This database was created by a newer version. Please update the app.");
            const bool fresh =
                scalar(
                    "SELECT COUNT(*) FROM sqlite_master WHERE type='table' AND name NOT LIKE 'sqlite_%'") ==
                0;
            require(!fresh || version == 0, "Database tables are missing. Restore a backup.");
            if (!fresh) {
                require(scalar("SELECT COUNT(*) FROM sqlite_master WHERE type='table' AND name IN "
                               "('admin','employees','shifts','stops')") == 4,
                        "The database is incomplete. Restore a backup before opening it.");
                require(
                    configured() || !scalar("SELECT EXISTS(SELECT 1 FROM employees)"),
                    "Admin settings are missing. Restore a backup rather than creating another password.");
                Query check(db, "PRAGMA quick_check");
                require(check.step() && check.str(0) == "ok",
                        "Database integrity check failed. Restore a backup.");
                require(!Query(db, "PRAGMA foreign_key_check").step(),
                        "Database contains orphaned entries. Restore a backup.");
                if (version == 0)
                    backup("pre-upgrade");
                else
                    require(scalar("SELECT COUNT(*) FROM sqlite_master WHERE type='trigger' AND "
                                   "name='snapshot_rate'") == 1 &&
                                !scalar("SELECT EXISTS(SELECT 1 FROM shifts WHERE rate IS NULL OR rate<0)"),
                            "Shift rate data is incomplete. Restore a backup.");
            }
            if (version == 0)
                transaction([&] {
                    exec("CREATE TABLE IF NOT EXISTS admin(key INTEGER PRIMARY KEY CHECK(key=1),salt BLOB "
                         "NOT NULL,verifier BLOB NOT NULL);"
                         "CREATE TABLE IF NOT EXISTS employees(key INTEGER PRIMARY KEY,name TEXT NOT NULL,id "
                         "TEXT COLLATE NOCASE UNIQUE NOT NULL,cents INTEGER NOT NULL);"
                         "CREATE TABLE IF NOT EXISTS shifts(key INTEGER PRIMARY KEY,employee INTEGER NOT "
                         "NULL REFERENCES employees ON DELETE CASCADE,day TEXT,job TEXT,lunch INTEGER);"
                         "CREATE TABLE IF NOT EXISTS stops(shift INTEGER NOT NULL REFERENCES shifts ON "
                         "DELETE CASCADE,seq INTEGER,place TEXT,note TEXT,start INTEGER,finish "
                         "INTEGER,PRIMARY KEY(shift,seq));"
                         "CREATE INDEX IF NOT EXISTS byEmployee ON shifts(employee,day);"
                         "ALTER TABLE shifts ADD COLUMN rate INTEGER;"
                         "UPDATE shifts SET rate=(SELECT cents FROM employees WHERE key=shifts.employee);"
                         "CREATE TRIGGER snapshot_rate AFTER INSERT ON shifts WHEN NEW.rate IS NULL BEGIN "
                         "UPDATE shifts SET rate=(SELECT cents FROM employees WHERE key=NEW.employee) WHERE "
                         "key=NEW.key; END;"
                         "PRAGMA user_version=1;");
                });
        } catch (...) {
            sqlite3_close(db);
            throw;
        }
    }
    ~Store() { sqlite3_close(db); }
    // SQLite online backup also captures committed changes from journal/WAL files.
    string backup(const string &prefix = "manual") {
        namespace fs = std::filesystem;
        const auto dir = fs::u8path(filename).parent_path() / "Backups";
        fs::create_directories(dir);
        fs::path dest;
        for (int i = 0;; ++i) {
            dest = dir / (prefix + "-" +
                          std::to_string(std::chrono::duration_cast<std::chrono::milliseconds>(
                                             std::chrono::system_clock::now().time_since_epoch())
                                             .count()) +
                          "-" + std::to_string(i) + ".db");
            if (!fs::exists(dest))
                break;
        }
        sqlite3 *copy = nullptr;
        bool ok = sqlite3_open_v2(dest.u8string().c_str(), &copy, SQLITE_OPEN_CREATE | SQLITE_OPEN_READWRITE,
                                  nullptr) == SQLITE_OK;
        sqlite3_backup *job = ok ? sqlite3_backup_init(copy, "main", db, "main") : nullptr;
        ok = job && sqlite3_backup_step(job, -1) == SQLITE_DONE;
        if (job)
            ok = sqlite3_backup_finish(job) == SQLITE_OK && ok;
        ok = sqlite3_close(copy) == SQLITE_OK && ok;
        if (!ok) {
            std::error_code ec;
            fs::remove(dest, ec);
            throw Error(
                "Backup failed. Check available space and folder permissions. No records were changed.");
        }
        return dest.u8string();
    }
    template <class F> void transaction(F f) {
        exec("BEGIN IMMEDIATE");
        try {
            f();
            exec("COMMIT");
        } catch (...) {
            sqlite3_exec(db, "ROLLBACK", nullptr, nullptr, nullptr);
            throw;
        }
    }
    bool configured() {
        Query q(db, "SELECT salt,verifier FROM admin WHERE key=1");
        if (!q.step())
            return false;
        q.bytes(0);
        q.bytes(1);
        return true;
    }
    bool verify(const string &p) {
        Query q(db, "SELECT salt,verifier FROM admin WHERE key=1");
        if (!q.step())
            return false;
        auto a = derive(p, q.bytes(0)), b = q.bytes(1);
        volatile unsigned diff = 0;
        for (size_t i = 0; i < a.size(); ++i)
            diff |= a[i] ^ b[i];
        return diff == 0;
    }
    void password(const string &p, const string &current = {}) {
        const bool change = !current.empty();
        require(trim(p).size() >= 8, "Use at least eight characters.");
        auto salt = randomSalt(), v = derive(p, salt);
        transaction([&] {
            if (change)
                require(verify(current), "The current password is incorrect.");
            else
                require(!configured(), "An admin password is already configured.");
            Query q(db, change ? "UPDATE admin SET salt=?,verifier=? WHERE key=1"
                               : "INSERT INTO admin(salt,verifier,key) VALUES(?,?,1)");
            q.bind(1, salt);
            q.bind(2, v);
            q.step();
            require(sqlite3_changes(db) == 1 && verify(p), "Admin settings could not be verified.");
        });
    }
    vector<Person> people() {
        vector<Person> a;
        Query q(db, "SELECT key,name,id,cents FROM employees ORDER BY name COLLATE NOCASE,id");
        while (q.step())
            a.push_back({q.num(0), q.str(1), q.str(2), q.num(3)});
        return a;
    }
    int person(const Person &p) {
        require(!p.id.empty() && p.id == trim(p.id) && !p.name.empty() && p.name == trim(p.name) &&
                    p.cents >= 0 && p.cents <= 100000000,
                "Name, employee ID and a non-negative wage are required.");
        Query dup(db, "SELECT key FROM employees WHERE id=? AND key<>?");
        dup.bind(1, p.id);
        dup.bind(2, p.key);
        require(!dup.step(), "This employee ID is already in use.");
        Query q(db, p.key ? "UPDATE employees SET name=?,id=?,cents=? WHERE key=?"
                          : "INSERT INTO employees(name,id,cents) VALUES(?,?,?)");
        q.bind(1, p.name);
        q.bind(2, p.id);
        q.bind(3, p.cents);
        if (p.key)
            q.bind(4, p.key);
        q.step();
        require(sqlite3_changes(db) == 1, "Could not save this employee. Refresh the list.");
        return p.key ? p.key : int(sqlite3_last_insert_rowid(db));
    }
    vector<Shift> shifts(int id) {
        Query q(db, "SELECT key,day,job,lunch,rate FROM shifts WHERE employee=? ORDER BY day DESC,key DESC");
        q.bind(1, id);
        vector<Shift> rows;
        while (q.step()) {
            Shift s{q.num(0), q.str(1), q.str(2), q.num(3), {}, q.num(4)};
            Query r(db, "SELECT place,note,start,finish FROM stops WHERE shift=? ORDER BY seq");
            r.bind(1, s.key);
            while (r.step())
                s.stops.push_back({r.str(0), r.str(1), r.num(2), r.num(3)});
            s.check(true);
            rows.push_back(s);
        }
        return rows;
    }
    // Call inside transaction() to keep each shift and all locations together.
    void writeShift(int id, const Shift &s, bool legacy = false) {
        require(sqlite3_get_autocommit(db) == 0, "A shift must be saved within a transaction.");
        s.check(legacy);
        for (const auto &r : s.stops) {
            Query duplicate(db,
                            "SELECT 1 FROM stops JOIN shifts ON stops.shift=shifts.key "
                            "WHERE employee=? AND day=? AND shifts.key<>? AND start<? AND finish>? LIMIT 1");
            duplicate.bind(1, id);
            duplicate.bind(2, s.date);
            duplicate.bind(3, s.key);
            duplicate.bind(4, r.end);
            duplicate.bind(5, r.start);
            require(!duplicate.step(), "These hours overlap another shift for the same employee and date.");
        }
        Query q(db, s.key ? "UPDATE shifts SET employee=?,day=?,job=?,lunch=? WHERE key=? AND employee=?"
                          : "INSERT INTO shifts(employee,day,job,lunch) VALUES(?,?,?,?)");
        q.bind(1, id);
        q.bind(2, s.date);
        q.bind(3, s.job);
        q.bind(4, s.lunch);
        if (s.key) {
            q.bind(5, s.key);
            q.bind(6, id);
        }
        q.step();
        require(sqlite3_changes(db) == 1, "Shift not found.");
        int k = s.key ? s.key : int(sqlite3_last_insert_rowid(db));
        if (s.key) {
            Query d(db, "DELETE FROM stops WHERE shift=?");
            d.bind(1, k);
            d.step();
        }
        int i = 0;
        for (auto &r : s.stops) {
            Query a(db, "INSERT INTO stops VALUES(?,?,?,?,?,?)");
            a.bind(1, k);
            a.bind(2, i++);
            a.bind(3, r.place);
            a.bind(4, r.note);
            a.bind(5, r.start);
            a.bind(6, r.end);
            a.step();
        }
    }
    enum Removal { Employee, Entry, AllShifts };
    void erase(Removal what, int k) {
        Query q(db, what == Employee ? "DELETE FROM employees WHERE key=?"
                    : what == Entry  ? "DELETE FROM shifts WHERE key=?"
                                     : "DELETE FROM shifts WHERE employee=?");
        q.bind(1, k);
        q.step();
    }
};
} // namespace tg
