#pragma once
#include "Store.h"
#include <filesystem>
#include <fstream>
#include <xlsxwriter.h>

namespace tg {
namespace fs = std::filesystem;
inline vector<string> fields(const string &line, char sep = ',') {
    vector<string> cells;
    string buf;
    bool quoted = false;
    for (size_t i = 0; i < line.size(); ++i) {
        char c = line[i];
        if (c == '"') {
            if (quoted && i + 1 < line.size() && line[i + 1] == '"') {
                buf += '"';
                ++i;
            } else
                quoted = !quoted;
        } else if (c == sep && !quoted) {
            cells.push_back(trim(buf));
            buf.clear();
        } else
            buf += c;
    }
    require(!quoted, "Unclosed quote in a legacy CSV row.");
    cells.push_back(trim(buf));
    return cells;
}
inline string isoDate(string date) {
    std::replace(date.begin(), date.end(), '-', '/');
    auto f = fields(date, '/');
    require(f.size() == 3, "Check the date format.");
    if (f[0].size() == 4)
        return f[0] + "-" + f[1] + "-" + f[2];
    char s[40];
    std::snprintf(s, sizeof(s), "%04d-%02d-%02d", number(f[2], 9999), number(f[0], 12), number(f[1], 31));
    return s;
}
inline vector<Shift> readLegacy(const fs::path &path) {
    vector<Shift> out;
    if (!fs::exists(path))
        return out;
    std::ifstream file(path);
    string line;
    require(bool(file), "Cannot read the old timesheet file.");
    require(bool(std::getline(file, line)), "CSV file is empty or unreadable.");
    require(line.find("Date,Job") != string::npos, "Expected the original Date,Job Number CSV header.");
    vector<int> totals;
    while (std::getline(file, line)) {
        if (trim(line).empty())
            continue;
        auto f = fields(line);
        require(f.size() == 9, "Expected nine columns in each timesheet row.");
        const auto day = isoDate(f[0]);
        if (!f[7].empty() && !f[8].empty()) {
            out.push_back({0, day, f[1], int(std::lround(amount(f[7]) * 60)), {}});
            totals.push_back(int(std::lround(amount(f[8]) * 60)));
        } else
            require(f[7].empty() && f[8].empty() && !out.empty() && out.back().date == day &&
                        out.back().job == f[1],
                    "A continuation row is missing its daily total.");
        auto starts = fields(f[4], ';'), ends = fields(f[5], ';');
        auto places = starts.size() > 1 ? fields(f[2], ';') : vector<string>{f[2]};
        auto notes = starts.size() > 1 ? fields(f[3], ';') : vector<string>{f[3]};
        require(starts.size() == ends.size() && places.size() == starts.size() &&
                    notes.size() == starts.size(),
                "Incomplete location details.");
        for (size_t i = 0; i < starts.size(); ++i)
            out.back().stops.push_back({places[i], notes[i], clockMinute(starts[i]), clockMinute(ends[i])});
    }
    require(file.eof(), "Could not finish reading the old CSV.");
    for (size_t i = 0; i < out.size(); ++i) {
        out[i].check(true);
        require(out[i].minutes() == totals[i],
                "Hours in an old file do not match its time intervals. Check the source before importing.");
    }
    return out;
}
struct MissingCSV : Error {
    using Error::Error;
};
inline int importFolder(Store &db, const fs::path &folder, bool allowMissing = false) {
    std::ifstream input(folder / "employees.txt");
    require(bool(input), "Select the folder containing employees.txt and the original _Entries.csv files.");
    string line;
    int count = 0;
    vector<string> seen;
    db.transaction([&] {
        while (std::getline(input, line)) {
            if (trim(line).empty())
                continue;
            if (line.compare(0, 3, "\xef\xbb\xbf") == 0)
                line.erase(0, 3);
            auto f = fields(line);
            require(f.size() == 3 && f[0].find_first_of("/\\:") == string::npos &&
                        f[0].find("..") == string::npos,
                    "Invalid employee record in employees.txt.");
            auto fileKey = f[0];
            for (auto &c : fileKey)
                if (c >= 'A' && c <= 'Z')
                    c += 'a' - 'A';
            require(std::find(seen.begin(), seen.end(), fileKey) == seen.end(),
                    "Multiple employees share a legacy file name. Check the files before importing.");
            seen.push_back(fileKey);
            try {
                int id = db.person({0, f[0], f[1], int(std::lround(amount(f[2]) * 100))});
                auto csv = folder / fs::u8path(f[0] + "_Entries.csv");
                require(!fs::is_symlink(csv), "Choose an original CSV instead of a symbolic link.");
                if (!allowMissing && !fs::exists(csv))
                    throw MissingCSV("No matching CSV for " + f[0] + ". No records imported yet.");
                for (auto &s : readLegacy(csv))
                    db.writeShift(id, s, true);
            } catch (const MissingCSV &) {
                throw;
            } catch (const std::exception &e) {
                throw Error("Import stopped at " + f[0] + ". " + e.what() + " No records imported.");
            }
            ++count;
        }
        require(input.eof() && count, "No complete employee records found.");
    });
    return count;
}
inline string safeCell(string s) {
    string t = trim(s);
    if (!t.empty() && string("+-=@").find(t.front()) != string::npos)
        s = "'" + s;
    string out = "\"";
    for (char c : s) {
        out += c;
        if (c == '"')
            out += c;
    }
    return out + "\"";
}
inline void csvReport(const fs::path &path, const vector<Shift> &rows) {
    std::ofstream out(path, std::ios::binary);
    require(bool(out), "Cannot create the CSV file.");
    out << "Date,Job Number,Locations,Descriptions,Time In,Time Out,Times,Lunch,Total Hours\r\n";
    for (auto &r : rows) {
        bool first = true;
        for (auto &s : r.stops) {
            out << r.date << ',' << safeCell(r.job) << ',' << safeCell(s.place) << ',' << safeCell(s.note)
                << ',' << hm(s.start) << ',' << hm(s.end) << ',' << decimal((s.end - s.start) / 60.0) << ',';
            if (first)
                out << decimal(r.lunch / 60.0) << ',' << decimal(r.minutes() / 60.0);
            else
                out << ',';
            first = false;
            out << "\r\n";
        }
    }
    out.close();
    require(bool(out), "Could not finish writing the CSV file.");
}
// Gregorian day number relative to the Sunday that starts each week.
inline int weekOf(const string &day) {
    int y = std::stoi(day.substr(0, 4)), m = std::stoi(day.substr(5, 2)), d = std::stoi(day.substr(8, 2));
    if (m < 3) {
        m += 12;
        --y;
    }
    int n = 365 * y + y / 4 - y / 100 + y / 400 + (153 * (m - 3) + 2) / 5 + d - 1;
    return (n + 3) / 7;
}
inline void workbook(const string &path, const Person &p, vector<Shift> shifts, bool withPay = false) {
    std::stable_sort(shifts.begin(), shifts.end(), [](auto &a, auto &b) {
        if (a.date != b.date)
            return a.date < b.date;
        auto start = [](const Shift &s) {
            int earliest = 1440;
            for (const auto &stop : s.stops)
                earliest = std::min(earliest, stop.start);
            return earliest;
        };
        return start(a) < start(b);
    });
    for (const auto &s : shifts) {
        s.check(true);
        require(!withPay || s.cents >= 0, "Shift is missing its saved pay rate.");
    }
    auto *book = workbook_new(path.c_str());
    require(book, "Cannot create workbook.");
    auto *sheet = workbook_add_worksheet(book, "Timesheet");
    auto *head = workbook_add_format(book);
    auto *money = workbook_add_format(book);
    auto *hours = workbook_add_format(book);
    if (!sheet || !head || !money || !hours) {
        workbook_close(book);
        throw Error("Unable to allocate workbook.");
    }
    format_set_bg_color(head, 0x15335C);
    format_set_font_color(head, 0xFFFFFF);
    format_set_bold(head);
    format_set_num_format(money, "$#,##0.00");
    format_set_num_format(hours, "0.00");
    worksheet_freeze_panes(sheet, 1, 0);
    worksheet_set_column(sheet, 0, 14, 16, nullptr);
    worksheet_set_column(sheet, 2, 4, 28, nullptr);
    int row = 0, col = 0, week = -1, total = 0;
    bool ok = true;
    int64_t weekPay = 0;
    for (auto name :
         {"Date", "Job", "Employee", "Location", "Notes", "Start", "End", "Site hours", "Break (min)",
          "Net hours", "Week to date", "OT hours", "Hourly rate", "Base pay", "Week base pay"})
        if (withPay || col < 12)
            ok &= worksheet_write_string(sheet, row, col++, name, head) == LXW_NO_ERROR;
    for (auto &s : shifts) {
        int w = weekOf(s.date);
        if (w != week) {
            week = w;
            total = 0;
            weekPay = 0;
        }
        total += s.minutes();
        bool first = true;
        for (auto &r : s.stops) {
            ++row;
            col = 0;
            for (const auto &v : {s.date, s.job, p.name, r.place, r.note, hm(r.start), hm(r.end)})
                ok &= worksheet_write_string(sheet, row, col++, v.c_str(), nullptr) == LXW_NO_ERROR;
            auto num = [&](double v, lxw_format *f) {
                ok &= worksheet_write_number(sheet, row, col++, v, f) == LXW_NO_ERROR;
            };
            num((r.end - r.start) / 60.0, hours);
            if (first) {
                num(s.lunch, nullptr);
                num(s.minutes() / 60.0, hours);
                num(total / 60.0, hours);
                num(std::min(s.minutes(), std::max(total - 2400, 0)) / 60.0, hours);
                if (withPay) {
                    const int64_t pay = (int64_t(s.minutes()) * s.cents + 30) / 60;
                    weekPay += pay;
                    num(s.cents / 100.0, money);
                    num(pay / 100.0, money);
                    num(weekPay / 100.0, money);
                }
                first = false;
            }
        }
    }
    auto e = workbook_close(book);
    require(ok && e == LXW_NO_ERROR,
            "Excel export failed. Check disk space and close the workbook in Excel.");
}
} // namespace tg
