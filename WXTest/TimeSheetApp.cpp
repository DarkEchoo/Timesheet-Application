#include <memory>
#include <wx/datectrl.h>
#include <wx/dcbuffer.h>
#include <wx/filefn.h>
#include <wx/filename.h>
#include <wx/listctrl.h>
#include <wx/snglinst.h>
#include <wx/stdpaths.h>
#include <wx/wx.h>
#ifdef _WIN32
#include <shlobj.h>
#endif
#include "Records.h"

using namespace tg;
namespace {
const wxColour ink("#102445"), muted("#475F7F"), blue("#164EBC"), pale("#EDF4FF"), navy("#0D2245"),
    teal("#75E2C8");
wxString W(const string &s) { return wxString::FromUTF8(s); }
string S(const wxString &s) { return s.ToStdString(wxConvUTF8); }
string field(wxTextCtrl *t) { return trim(S(t->GetValue())); }
void alert(wxWindow *parent, const std::exception &e) {
    wxMessageBox(W(e.what()), "Please check", wxOK | wxICON_WARNING, parent);
}
wxStaticText *label(wxWindow *p, wxString value, int size = 10, wxColour c = ink, bool bold = false) {
    auto *l = new wxStaticText(p, wxID_ANY, value);
    l->SetForegroundColour(c);
    wxFont f = p->GetFont();
    f.SetPointSize(size);
    if (bold)
        f.MakeBold();
    l->SetFont(f);
    return l;
}
wxButton *action(wxWindow *p, wxString title, bool primary = false, int id = wxID_ANY) {
    auto *b = new wxButton(p, id, title);
    b->SetMinSize(p->FromDIP(wxSize(-1, 34)));
    if (primary) {
        b->SetBackgroundColour(blue);
        b->SetForegroundColour(*wxWHITE);
        b->SetFont(b->GetFont().Bold());
    }
    return b;
}
wxPanel *card(wxWindow *parent, wxColour c, wxBoxSizer *&box, int dir = wxVERTICAL, int pad = 16) {
    auto *p = new wxPanel(parent);
    p->SetBackgroundColour(c);
    auto *outer = new wxBoxSizer(wxVERTICAL);
    box = new wxBoxSizer(dir);
    outer->Add(box, 1, wxEXPAND | wxALL, p->FromDIP(pad));
    p->SetSizer(outer);
    return p;
}
class Clock : public wxPanel {
  public:
    Clock(wxWindow *p) : wxPanel(p, wxID_ANY, wxDefaultPosition, p->FromDIP(wxSize(48, 48))) {
        SetBackgroundStyle(wxBG_STYLE_PAINT);
        Bind(wxEVT_PAINT, [this](wxPaintEvent &) {
            wxAutoBufferedPaintDC dc(this);
            dc.SetBackground(wxBrush(navy));
            dc.Clear();
            auto pos = GetClientSize();
            int x = pos.x / 2, y = pos.y / 2, r = std::min(x, y) - FromDIP(3);
            dc.SetPen(*wxTRANSPARENT_PEN);
            dc.SetBrush(wxBrush("#2466DC"));
            dc.DrawCircle(x, y, r);
            dc.SetPen(wxPen(*wxWHITE, FromDIP(3)));
            dc.DrawLine(x, y, x, y - r * 2 / 3);
            dc.DrawLine(x, y, x + r / 2, y + r / 4);
            dc.SetBrush(wxBrush(teal));
            dc.SetPen(*wxTRANSPARENT_PEN);
            dc.DrawCircle(x, y, FromDIP(3));
        });
    }
};
struct Form : wxDialog {
    wxBoxSizer *box;
    Form(wxWindow *owner, wxString title, wxString desc) : wxDialog(owner, wxID_ANY, title) {
        SetBackgroundColour(*wxWHITE);
        auto *layout = new wxBoxSizer(wxVERTICAL);
        box = new wxBoxSizer(wxVERTICAL);
        layout->Add(box, 1, wxEXPAND | wxALL, FromDIP(22));
        SetSizer(layout);
        box->Add(label(this, title, 17, navy, true), 0, wxBOTTOM, 6);
        box->Add(label(this, desc, 10, muted), 0, wxBOTTOM, 12);
    }
    wxTextCtrl *input(wxString name, wxString text = "", bool password = false) {
        box->Add(label(this, name, 10, ink, true), 0, wxTOP | wxBOTTOM, 5);
        auto *t = new wxTextCtrl(this, wxID_ANY, text, wxDefaultPosition, FromDIP(wxSize(352, 32)),
                                 password ? wxTE_PASSWORD : 0);
        box->Add(t, 0, wxEXPAND | wxBOTTOM, 5);
        return t;
    }
    void finish(wxString caption) {
        auto *r = new wxBoxSizer(wxHORIZONTAL);
        r->AddStretchSpacer();
        r->Add(action(this, "Cancel", false, wxID_CANCEL), 0, wxRIGHT, 9);
        auto *ok = action(this, caption, true, wxID_OK);
        r->Add(ok);
        box->Add(r, 0, wxEXPAND | wxTOP, 18);
        ok->SetDefault();
        Fit();
        CentreOnParent();
    }
};
string dateToday() { return S(wxDateTime::Today().FormatISODate()); }
wxString dataFolder() {
#ifdef _WIN32
    PWSTR p = nullptr;
    require(SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, KF_FLAG_CREATE, nullptr, &p)),
            "Windows could not locate the local app data folder.");
    wxString dir(p);
    CoTaskMemFree(p);
    dir += "\\Timesheet Generator";
#else
    wxString dir = wxStandardPaths::Get().GetUserLocalDataDir();
#endif
    require(wxDirExists(dir) || wxFileName::Mkdir(dir, 0700, wxPATH_MKDIR_FULL),
            "Could not create a writable local data folder.");
    return dir;
}
class Frame : public wxFrame {
    Store &db;
    wxString folder;
    bool admin = false;
    vector<Person> people;
    vector<Shift> shifts;
    vector<int> matches, visible;
    wxListBox *team;
    wxListCtrl *table;
    wxTextCtrl *find, *filter;
    wxChoice *sort;
    wxStaticText *name, *subtitle, *role, *count, *total, *overtime, *status, *empty;
    wxButton *access, *create, *newShift, *exportBtn, *edit, *remove, *view;
    wxMenuItem *change, *backup, *import, *editPerson, *deletePerson, *clear;
    int selected = -1;
    enum {
        Admin = wxID_HIGHEST + 40,
        Change,
        Import,
        Backup,
        OpenData,
        EditPerson,
        DeletePerson,
        Clear,
        RefreshList
    };
    Person &current() {
        require(selected >= 0 && selected < int(people.size()), "Choose an employee first.");
        return people[selected];
    }
    void note(wxString s) { status->SetLabel(s); }
    template <class F> void guard(F f) {
        try {
            f();
        } catch (const std::exception &e) {
            alert(this, e);
        }
    }
    template <class F> void on(wxButton *b, F f) {
        b->Bind(wxEVT_BUTTON, [this, f](wxCommandEvent &) { guard(f); });
    }
    void sync() {
        bool has = selected >= 0;
        create->Enable(admin);
        newShift->Enable(has);
        for (auto *item : {create, newShift}) {
            item->SetBackgroundColour(item->IsEnabled() ? blue : pale);
            item->SetForegroundColour(item->IsEnabled() ? *wxWHITE : muted);
            item->Refresh();
        }
        exportBtn->Enable(has && !shifts.empty());
        role->SetLabel(admin ? "ADMIN MODE" : "STANDARD MODE");
        access->SetLabel(admin ? "Sign out" : (db.configured() ? "Admin sign in" : "Set up admin"));
        change->Enable(admin);
        import->Enable(admin);
        backup->Enable(admin);
        editPerson->Enable(admin && has);
        deletePerson->Enable(admin && has);
        clear->Enable(admin && has && !shifts.empty());
        bool pick = table->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED) >= 0;
        view->Enable(pick);
        edit->Enable(admin && pick);
        remove->Enable(admin && pick);
        access->GetParent()->Layout();
    }
    void paintRows() {
        table->Freeze();
        table->DeleteAllItems();
        visible.clear();
        auto needle = filter->GetValue().Lower();
        int week = weekOf(dateToday()), mins = 0;
        for (int i = 0; i < int(shifts.size()); ++i) {
            auto &s = shifts[i];
            if (weekOf(s.date) == week)
                mins += s.minutes();
            string text = s.date + " " + s.job;
            for (auto &stop : s.stops)
                text += " " + stop.place + " " + stop.note;
            if (needle.empty() || W(text).Lower().Contains(needle))
                visible.push_back(i);
        }
        int order = sort->GetSelection();
        if (order > 0)
            std::stable_sort(visible.begin(), visible.end(), [&](int a, int b) {
                return order == 1 ? shifts[a].job < shifts[b].job
                                  : shifts[a].stops.front().place < shifts[b].stops.front().place;
            });
        for (int idx : visible) {
            auto &s = shifts[idx];
            long line = table->InsertItem(table->GetItemCount(), W(s.date));
            table->SetItem(line, 1, W(s.job));
            string sites;
            for (auto &t : s.stops) {
                if (!sites.empty())
                    sites += ", ";
                sites += t.place;
            }
            table->SetItem(line, 2, W(sites));
            int start = 1440, end = 0;
            for (const auto &stop : s.stops) {
                start = std::min(start, stop.start);
                end = std::max(end, stop.end);
            }
            table->SetItem(line, 3, W(hm(start) + " - " + hm(end)));
            table->SetItem(line, 4, W(std::to_string(s.lunch) + " min"));
            table->SetItem(line, 5, W(decimal(s.minutes() / 60.0)));
            if (line % 2)
                table->SetItemBackgroundColour(line, wxColour("#F2F6FD"));
        }
        table->Thaw();
        empty->Show(visible.empty());
        table->Show(!visible.empty());
        empty->SetLabel(
            selected < 0
                ? (people.empty()
                       ? (admin ? "Create your first employee or import version 1 records from Tools."
                                : "Sign in as admin to create your first employee.")
                       : "No matching employee.")
                : (shifts.empty() ? "No shifts yet. Select Add shift to record the first one."
                                  : "No shifts match this filter."));
        total->SetLabel(W(decimal(mins / 60.0) + " h"));
        overtime->SetLabel(W(decimal(std::max(0, mins - 2400) / 60.0) + " h"));
        count->SetLabel(W(std::to_string(shifts.size())));
        sync();
        table->GetParent()->Layout();
        Layout();
    }
    void choose(int index) {
        selected = index;
        shifts.clear();
        filter->ChangeValue("");
        if (index >= 0) {
            auto &p = current();
            name->SetLabel(W(p.name));
            subtitle->SetLabel(
                W("Employee " + p.id + (admin ? "    /    $" + decimal(p.cents / 100.0) + " per hour" : "")));
            try {
                shifts = db.shifts(p.key);
            } catch (...) {
                team->SetSelection(wxNOT_FOUND);
                choose(-1);
                throw;
            }
        } else {
            name->SetLabel("Time overview");
            subtitle->SetLabel("Choose an employee to view their hours.");
        }
        name->GetParent()->Layout();
        paintRows();
    }
    void list(int key = 0) {
        team->Clear();
        matches.clear();
        int target = 0;
        auto needle = find->GetValue().Lower();
        for (int i = 0; i < int(people.size()); ++i) {
            auto &p = people[i];
            auto title = W(p.name + "   /   " + p.id);
            if (!needle.empty() && !title.Lower().Contains(needle))
                continue;
            if (p.key == key)
                target = int(matches.size());
            matches.push_back(i);
            team->Append(title);
        }
        if (!matches.empty())
            team->SetSelection(target);
        choose(matches.empty() ? -1 : matches[target]);
    }
    void reload(int key = 0) {
        people = db.people();
        find->ChangeValue("");
        list(key);
    }
    void signin(bool update = false) {
        if (admin && !update) {
            admin = false;
            choose(selected);
            note("Signed out of admin mode.");
            return;
        }
        bool first = !db.configured();
        Form dlg(this,
                 update  ? "Change admin password"
                 : first ? "Set up admin"
                         : "Admin sign in",
                 first    ? "Set a password once for this Windows profile."
                 : update ? "Confirm your current password before changing it."
                          : "Enter your existing password to manage employees.");
        auto *old = update ? dlg.input("Current password", "", true) : nullptr;
        auto *pw = dlg.input(first || update ? "New password (at least 8 characters)" : "Password", "", true);
        auto *repeat = first || update ? dlg.input("Confirm password", "", true) : nullptr;
        dlg.finish(first ? "Create password" : update ? "Update password" : "Sign in");
        (old ? old : pw)->SetFocus();
        while (dlg.ShowModal() == wxID_OK) {
            try {
                string secret = S(pw->GetValue());
                if (old)
                    require(!old->IsEmpty(), "Enter your current password.");
                if (repeat) {
                    require(secret == S(repeat->GetValue()), "The two passwords do not match.");
                    db.password(secret, old ? S(old->GetValue()) : string{});
                } else
                    require(db.verify(secret), "Incorrect password. Try again.");
            } catch (const std::exception &e) {
                alert(this, e);
                pw->SetFocus();
                pw->SelectAll();
                continue;
            }
            admin = true;
            choose(selected);
            note(first    ? "Admin password saved. You can now create employees."
                 : update ? "Password updated."
                          : "Admin mode enabled.");
            return;
        }
    }
    void profile(bool editing) {
        if (!admin)
            return;
        Person p = editing ? current() : Person{};
        Form dlg(this, editing ? "Edit employee" : "Create employee",
                 "Employee IDs stay unique, even for people with the same name.");
        auto *n = dlg.input("Full name", W(p.name));
        auto *i = dlg.input("Employee ID", W(p.id));
        auto *w = dlg.input("Hourly rate ($)", editing ? W(decimal(p.cents / 100.0)) : "");
        w->SetHint("25.00");
        i->SetHint("00123");
        n->SetFocus();
        dlg.finish(editing ? "Save changes" : "Create employee");
        while (dlg.ShowModal() == wxID_OK) {
            int key = 0;
            try {
                p.name = field(n);
                p.id = field(i);
                require(!p.name.empty() && !p.id.empty(), "Enter a name and employee ID.");
                require(n->GetValue().size() <= 70 && i->GetValue().size() <= 32,
                        "Use up to 70 characters for name and 32 for ID.");
                auto value = amount(field(w)) * 100;
                require(std::abs(value - std::round(value)) < 1e-6,
                        "Use at most two decimal places for the hourly rate.");
                p.cents = int(std::round(value));
                db.transaction([&] { key = db.person(p); });
            } catch (const std::exception &e) {
                alert(this, e);
                continue;
            }
            reload(key);
            note(editing ? "Employee changes saved." : "Employee created and selected.");
            return;
        }
    }
    int rowIndex() {
        long sel = table->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED);
        require(sel >= 0 && sel < long(visible.size()), "Choose a shift first.");
        return visible[sel];
    }
    void shift(bool existing, bool readonly = false) {
        if (existing && !admin)
            readonly = true;
        auto &who = current();
        Shift s = existing ? shifts[rowIndex()] : Shift{0, dateToday(), "", 30, {}};
        Form dlg(this,
                 readonly   ? "Shift details"
                 : existing ? "Edit shift"
                            : "Add shift",
                 W(who.name + "    /    " + who.id +
                   (admin && existing ? "    /    $" + decimal(s.cents / 100.0) + " per hour" : "")));
        wxDateTime dt;
        dt.ParseISODate(W(s.date));
        auto *line = new wxFlexGridSizer(3, 8, 12);
        line->AddGrowableCol(1);
        for (auto t : {"Date", "Job number", "Lunch (minutes)"})
            line->Add(label(&dlg, t, 10, ink, true));
        auto *date = new wxDatePickerCtrl(&dlg, wxID_ANY, dt, wxDefaultPosition, FromDIP(wxSize(152, 32)),
                                          wxDP_DROPDOWN | wxDP_SHOWCENTURY);
        auto *job = new wxTextCtrl(&dlg, wxID_ANY, W(s.job));
        auto *lunch = new wxTextCtrl(&dlg, wxID_ANY, W(std::to_string(s.lunch)));
        for (wxWindow *win : vector<wxWindow *>{date, job, lunch}) {
            line->Add(win, 0, wxEXPAND);
            win->Enable(!readonly);
        }
        dlg.box->Add(line, 0, wxEXPAND | wxBOTTOM, 18);
        auto *grid = new wxFlexGridSizer(4, 6, 9);
        grid->AddGrowableCol(1);
        for (auto t : {"Location", "Work description", "Start", "End"})
            grid->Add(label(&dlg, t, 10, ink, true));
        wxTextCtrl *cells[6][4];
        int sizes[] = {158, 210, 88, 88};
        for (int i = 0; i < 6; ++i) {
            for (int j = 0; j < 4; ++j) {
                auto *&t = cells[i][j];
                t = new wxTextCtrl(&dlg, wxID_ANY, "", wxDefaultPosition, FromDIP(wxSize(sizes[j], 31)));
                t->SetEditable(!readonly);
                if (i < int(s.stops.size())) {
                    auto &r = s.stops[i];
                    t->SetValue(W(j == 0 ? r.place : j == 1 ? r.note : j == 2 ? hm(r.start) : hm(r.end)));
                } else if (i == 0 && !readonly)
                    t->SetHint(j == 0 ? "Site name" : j == 1 ? "Optional" : j == 2 ? "07:00" : "15:30");
                grid->Add(t, 0, wxEXPAND);
            }
        }
        dlg.box->Add(grid, 0, wxEXPAND);
        auto *bar = new wxBoxSizer(wxHORIZONTAL);
        auto *add = action(&dlg, "+ Location");
        auto *drop = action(&dlg, "Remove last");
        bar->Add(add, 0, wxRIGHT, 6);
        bar->Add(drop);
        bar->AddStretchSpacer();
        auto *sum = label(&dlg, "", 11, blue, true);
        bar->Add(sum, 0, wxALIGN_CENTER_VERTICAL);
        dlg.box->Add(bar, 0, wxEXPAND | wxTOP, 12);
        dlg.box->Add(label(&dlg,
                           "Use 24-hour times or AM/PM. Enter the lunch break once for the whole shift.", 9,
                           muted),
                     0, wxTOP, 10);
        int n = std::max(1, int(s.stops.size()));
        auto read = [&] {
            Shift copy{
                s.key, S(date->GetValue().FormatISODate()), field(job), number(field(lunch), 1439), {}};
            for (int i = 0; i < n; ++i)
                copy.stops.push_back({field(cells[i][0]), field(cells[i][1]), clockMinute(field(cells[i][2])),
                                      clockMinute(field(cells[i][3]))});
            return copy;
        };
        auto calc = [&] {
            try {
                sum->SetLabel(W("Net  " + decimal(read().minutes() / 60.0) + " h"));
            } catch (...) {
                sum->SetLabel("Net  --");
            }
            bar->Layout();
        };
        auto resize = [&] {
            for (int i = 0; i < 6; ++i)
                for (auto *t : cells[i])
                    grid->Show(t, i < n);
            add->Enable(n < 6);
            drop->Enable(n > 1);
            dlg.Layout();
            dlg.Fit();
            calc();
        };
        add->Bind(wxEVT_BUTTON, [&](wxCommandEvent &) {
            if (n < 6) {
                ++n;
                resize();
                cells[n - 1][0]->SetFocus();
            }
        });
        drop->Bind(wxEVT_BUTTON, [&](wxCommandEvent &) {
            if (n > 1) {
                --n;
                resize();
            }
        });
        dlg.Bind(wxEVT_TEXT, [&](wxCommandEvent &e) {
            calc();
            e.Skip();
        });
        if (readonly) {
            add->Hide();
            drop->Hide();
            dlg.box->Add(action(&dlg, "Close", false, wxID_CANCEL), 0, wxALIGN_RIGHT | wxTOP, 14);
        } else
            dlg.finish("Save shift");
        resize();
        dlg.CentreOnParent();
        job->SetFocus();
        while (dlg.ShowModal() == wxID_OK && !readonly) {
            try {
                auto draft = read();
                draft.check();
                string msg = who.name + "  /  " + draft.date + "\n" + std::to_string(n) + " location(s), " +
                             std::to_string(draft.lunch) +
                             " min break\nNet time: " + decimal(draft.minutes() / 60.0) + " hours";
                if (wxMessageBox(W(msg), "Save this shift?", wxYES_NO | wxICON_QUESTION, this) != wxYES)
                    continue;
                db.transaction([&] { db.writeShift(who.key, draft); });
            } catch (const std::exception &e) {
                alert(this, e);
                continue;
            }
            choose(selected);
            note("Shift saved.");
            return;
        }
    }
    void exportData() {
        auto &p = current();
        wxFileDialog save(this, "Export all shifts", "", "Timesheet.xlsx",
                          "Excel workbook (*.xlsx)|*.xlsx|CSV file (*.csv)|*.csv",
                          wxFD_SAVE | wxFD_OVERWRITE_PROMPT);
        if (save.ShowModal() != wxID_OK)
            return;
        wxFileName path(save.GetPath());
        bool csv = save.GetFilterIndex() == 1;
        if (!path.HasExt())
            path.SetExt(csv ? "csv" : "xlsx");
        require(path.GetExt().Lower() == (csv ? "csv" : "xlsx"),
                "Match the file extension to the chosen report format.");
        const auto dest = path.GetFullPath();
        if (dest != save.GetPath() && wxFileExists(dest) &&
            wxMessageBox("Replace the existing file?\n" + dest, "Confirm export",
                         wxYES_NO | wxNO_DEFAULT | wxICON_WARNING, this) != wxYES)
            return;
        auto temp = wxFileName::CreateTempFileName(path.GetPathWithSep() + "tg-");
        require(!temp.empty(), "Cannot write in that folder.");
        try {
            if (csv)
                csvReport(fs::u8path(S(temp)), shifts);
            else
                workbook(S(temp), p, shifts, admin);
#ifdef _WIN32
            require(
                MoveFileExW(temp.wc_str(), dest.wc_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH),
                "Cannot replace that report. Check permissions and close the file in Excel.");
#else
            fs::rename(fs::u8path(S(temp)), fs::u8path(S(dest)));
#endif
        } catch (...) {
            if (wxFileExists(temp))
                wxRemoveFile(temp);
            throw;
        }
        note("Export complete.");
    }
    void legacy() {
        if (!admin)
            return;
        wxDirDialog pick(this, "Choose the original folder with employees.txt and CSV files");
        if (pick.ShowModal() != wxID_OK)
            return;
        if (wxMessageBox(
                "Import employee profiles and matching _Entries.csv files?\n\nSelect a complete copy. Excel "
                "edits are not imported. Duplicate IDs cancel the import. Original files stay unchanged.",
                "Import version 1 data", wxYES_NO | wxICON_QUESTION, this) != wxYES)
            return;
        if (!people.empty())
            db.backup("pre-import");
        const auto source = fs::u8path(S(pick.GetPath()));
        int n;
        try {
            n = importFolder(db, source);
        } catch (const MissingCSV &e) {
            if (wxMessageBox(W(e.what()) + "\n\nImport all profiles with missing CSVs as employees with no "
                                           "shifts? Existing CSVs will still be checked.",
                             "Missing shift records", wxYES_NO | wxNO_DEFAULT | wxICON_WARNING,
                             this) != wxYES)
                return;
            n = importFolder(db, source, true);
        }
        reload();
        note(W("Imported " + std::to_string(n) + " employee(s). Check their totals."));
    }
    void erase(Store::Removal what) {
        if (!admin)
            return;
        auto &p = current();
        int k = what == Store::Entry ? shifts[rowIndex()].key : p.key;
        string question = what == Store::Employee ? "Delete this employee and all shifts?"
                          : what == Store::Entry  ? "Delete the selected shift?"
                                                  : "Clear every shift for this employee?";
        if (wxMessageBox(W(question + "\n" + p.name + " (" + p.id + ")\nThis cannot be undone."),
                         "Confirm deletion", wxYES_NO | wxNO_DEFAULT | wxICON_WARNING, this) != wxYES)
            return;
        db.backup("pre-delete");
        db.erase(what, k);
        reload(what == Store::Employee ? 0 : p.key);
        note("Deleted.");
    }

  public:
    Frame(Store &store, wxString dir)
        : wxFrame(nullptr, wxID_ANY, "Timesheet Generator"), db(store), folder(dir) {
        SetBackgroundColour(pale);
#ifdef _WIN32
        SetIcon(wxIcon("APPICON", wxBITMAP_TYPE_ICO_RESOURCE));
#endif
        auto *mb = new wxMenuBar();
        auto *a = new wxMenu;
        auto *t = new wxMenu;
        auto *h = new wxMenu;
        a->Append(Admin, "Toggle admin mode\tCtrl+L");
        change = a->Append(Change, "Change password...");
        a->AppendSeparator();
        editPerson = a->Append(EditPerson, "Edit employee...");
        deletePerson = a->Append(DeletePerson, "Delete employee...");
        clear = a->Append(Clear, "Clear employee shifts...");
        t->Append(RefreshList, "Refresh employees\tF5");
        import = t->Append(Import, "Import version 1 records...");
        backup = t->Append(Backup, "Back up database...");
        t->Append(OpenData, "Open data folder");
        t->AppendSeparator();
        t->Append(wxID_EXIT, "Exit");
        h->Append(wxID_HELP, "Quick guide\tF1");
        h->Append(wxID_ABOUT, "About");
        mb->Append(a, "&Admin");
        mb->Append(t, "&Tools");
        mb->Append(h, "&Help");
        SetMenuBar(mb);
        auto *layout = new wxBoxSizer(wxVERTICAL);
        wxBoxSizer *head;
        auto *top = card(this, navy, head, wxHORIZONTAL, 18);
        head->Add(new Clock(top), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 14);
        auto *titles = new wxBoxSizer(wxVERTICAL);
        titles->Add(label(top, "Timesheet Generator", 17, *wxWHITE, true));
        titles->Add(label(top, "Hours and job sites   /   Weekly reports", 10, wxColour("#C1D5F9")), 0, wxTOP,
                    3);
        head->Add(titles, 1, wxALIGN_CENTER_VERTICAL);
        role = label(top, "STANDARD MODE", 9, teal, true);
        head->Add(role, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 18);
        access = action(top, "Admin sign in");
        access->SetMinSize(FromDIP(wxSize(146, 36)));
        head->Add(access, 0, wxALIGN_CENTER_VERTICAL);
        layout->Add(top, 0, wxEXPAND);
        auto *body = new wxBoxSizer(wxHORIZONTAL);
        wxBoxSizer *side;
        auto *left = card(this, *wxWHITE, side);
        left->SetMinSize(FromDIP(wxSize(242, -1)));
        side->Add(label(left, "Employees", 14, navy, true), 0, wxBOTTOM, 14);
        find = new wxTextCtrl(left, wxID_ANY, "", wxDefaultPosition, FromDIP(wxSize(175, 34)));
        find->SetHint("Find name or ID");
        find->SetName("Search employees");
        side->Add(find, 0, wxEXPAND | wxBOTTOM, 12);
        team = new wxListBox(left, wxID_ANY, wxDefaultPosition, FromDIP(wxSize(185, 140)), 0, nullptr,
                             wxLB_SINGLE | wxLB_HSCROLL | wxBORDER_NONE);
        team->SetName("Employees");
        side->Add(team, 1, wxEXPAND);
        create = action(left, "+ Create employee", true);
        side->Add(create, 0, wxEXPAND | wxTOP, 10);
        body->Add(left, 0, wxEXPAND | wxRIGHT, 16);
        auto *content = new wxBoxSizer(wxVERTICAL);
        wxBoxSizer *profileLine;
        auto *profileCard = card(this, *wxWHITE, profileLine, wxHORIZONTAL);
        auto *profileName = new wxBoxSizer(wxVERTICAL);
        name = label(profileCard, "Time overview", 16, navy, true);
        name->SetWindowStyleFlag(wxST_ELLIPSIZE_END | wxST_NO_AUTORESIZE);
        subtitle = label(profileCard, "Choose an employee to view their hours.", 10, muted);
        profileName->Add(name, 0, wxEXPAND | wxBOTTOM, 4);
        profileName->Add(subtitle, 0, wxEXPAND);
        profileLine->Add(profileName, 1, wxALIGN_CENTER_VERTICAL);
        exportBtn = action(profileCard, "Export...");
        newShift = action(profileCard, "+ Add shift", true);
        profileLine->Add(exportBtn, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 8);
        profileLine->Add(newShift, 0, wxALIGN_CENTER_VERTICAL);
        content->Add(profileCard, 0, wxEXPAND | wxBOTTOM, 12);
        auto *stats = new wxBoxSizer(wxHORIZONTAL);
        auto metric = [&](wxString title, int gap) {
            wxBoxSizer *col;
            auto *box = card(this, *wxWHITE, col, wxVERTICAL, 14);
            col->Add(label(box, title, 10, muted, true), 0, wxBOTTOM, 5);
            auto *v = label(box, "0.00 h", 19, blue, true);
            col->Add(v);
            stats->Add(box, 1, wxEXPAND | wxRIGHT, gap);
            return v;
        };
        total = metric("This week", 12);
        overtime = metric("Overtime", 12);
        count = metric("All shifts", 0);
        content->Add(stats, 0, wxEXPAND | wxBOTTOM, 12);
        wxBoxSizer *data;
        auto *ledger = card(this, *wxWHITE, data);
        auto *r = new wxBoxSizer(wxHORIZONTAL);
        r->Add(label(ledger, "Shift history", 13, ink, true), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 15);
        filter = new wxTextCtrl(ledger, wxID_ANY, "", wxDefaultPosition, FromDIP(wxSize(175, 32)));
        filter->SetHint("Date, job, location or note");
        filter->SetName("Filter shifts");
        r->Add(filter, 1, wxALIGN_CENTER_VERTICAL | wxRIGHT, 12);
        sort = new wxChoice(ledger, wxID_ANY);
        sort->Append("Newest first");
        sort->Append("Job number");
        sort->Append("Location");
        sort->SetSelection(0);
        r->Add(sort, 0, wxALIGN_CENTER_VERTICAL);
        data->Add(r, 0, wxEXPAND | wxBOTTOM, 14);
        table = new wxListCtrl(ledger, wxID_ANY, wxDefaultPosition, FromDIP(wxSize(500, 120)),
                               wxLC_REPORT | wxLC_SINGLE_SEL | wxBORDER_NONE);
        table->SetName("Shifts");
        int widths[] = {102, 72, 156, 126, 78, 68};
        int i = 0;
        for (auto text : {"Date", "Job", "Location", "Time", "Break", "Hours"}) {
            table->InsertColumn(i, text, wxLIST_FORMAT_LEFT, FromDIP(widths[i]));
            ++i;
        }
        data->Add(table, 1, wxEXPAND);
        empty = label(ledger, "", 11, muted);
        data->Add(empty, 1, wxALIGN_CENTER_HORIZONTAL | wxTOP, 36);
        auto *row = new wxBoxSizer(wxHORIZONTAL);
        view = action(ledger, "Details");
        edit = action(ledger, "Edit shift");
        remove = action(ledger, "Delete shift");
        row->Add(view, 0, wxRIGHT, 8);
        row->Add(edit);
        row->AddStretchSpacer();
        row->Add(remove);
        data->Add(row, 0, wxEXPAND | wxTOP, 12);
        content->Add(ledger, 1, wxEXPAND);
        body->Add(content, 1, wxEXPAND);
        layout->Add(body, 1, wxEXPAND | wxALL, 16);
        status = label(this, "Local storage   /   Week starts Sunday", 10, muted);
        layout->Add(status, 0, wxLEFT | wxRIGHT | wxBOTTOM, 16);
        SetSizer(layout);
        SetMinClientSize(FromDIP(wxSize(890, 595)));
        SetClientSize(FromDIP(wxSize(1080, 680)));
        Centre();
        on(access, [this] { signin(); });
        on(create, [this] { profile(false); });
        on(newShift, [this] { shift(false); });
        on(exportBtn, [this] { exportData(); });
        on(view, [this] { shift(true, true); });
        on(edit, [this] {
            if (admin)
                shift(true);
        });
        on(remove, [this] { erase(Store::Entry); });
        team->Bind(wxEVT_LISTBOX,
                   [this](wxCommandEvent &e) { guard([&] { choose(matches.at(e.GetSelection())); }); });
        find->Bind(wxEVT_TEXT, [this](wxCommandEvent &) { guard([&] { list(); }); });
        filter->Bind(wxEVT_TEXT, [this](wxCommandEvent &) { guard([&] { paintRows(); }); });
        sort->Bind(wxEVT_CHOICE, [this](wxCommandEvent &) { guard([&] { paintRows(); }); });
        for (auto evt : {wxEVT_LIST_ITEM_SELECTED, wxEVT_LIST_ITEM_DESELECTED})
            table->Bind(evt, [this](wxListEvent &) { guard([&] { sync(); }); });
        table->Bind(wxEVT_LIST_ITEM_ACTIVATED, [this](wxListEvent &) { guard([&] { shift(true, true); }); });
        Bind(wxEVT_MENU, [this](wxCommandEvent &e) {
            guard([&] {
                switch (e.GetId()) {
                case Admin:
                    signin();
                    break;
                case Change:
                    if (admin)
                        signin(true);
                    break;
                case EditPerson:
                    profile(true);
                    break;
                case DeletePerson:
                    erase(Store::Employee);
                    break;
                case Clear:
                    erase(Store::AllShifts);
                    break;
                case Import:
                    legacy();
                    break;
                case Backup:
                    if (admin)
                        wxMessageBox("Backup saved to\n" + W(db.backup()), "Database backup",
                                     wxOK | wxICON_INFORMATION, this);
                    break;
                case OpenData:
                    wxLaunchDefaultApplication(folder);
                    break;
                case RefreshList:
                    reload();
                    break;
                case wxID_EXIT:
                    Close();
                    break;
                case wxID_ABOUT:
                    wxMessageBox(
                        "Timesheet Generator 1.1.1\nJesse Earl\nC++ / wxWidgets / SQLite / libxlsxwriter",
                        "About", wxOK | wxICON_INFORMATION, this);
                    break;
                case wxID_HELP:
                    wxMessageBox("Set up admin once, then create an employee. Sign in again after restarting "
                                 "to manage records.\n\nUse Tools > Import version 1 records to copy old "
                                 "employee and CSV files.\n\nSelect an employee to add a shift. Double-click "
                                 "a row for all locations. Export includes all shifts for that "
                                 "employee.\n\nWeekly totals start Sunday. Overtime starts after 40 hours. "
                                 "Only admin Excel exports include pay. Saved rates exclude premiums.",
                                 "Quick guide", wxOK | wxICON_INFORMATION, this);
                    break;
                default:
                    e.Skip();
                }
            });
        });
        reload();
    }
};
class App : public wxApp {
    std::unique_ptr<Store> db;
    std::unique_ptr<wxSingleInstanceChecker> one;

  public:
    bool OnInit() override {
        try {
            SetAppName("Timesheet Generator");
            auto dir = dataFolder();
#ifdef _WIN32
            one =
                std::make_unique<wxSingleInstanceChecker>("JesseEarl.TimesheetGenerator11-" + wxGetUserId());
            require(!one->IsAnotherRunning(), "Timesheet Generator 1.1 is already open.");
#endif
            db = std::make_unique<Store>(S(dir + wxFileName::GetPathSeparator() + "timesheet.db"));
            auto *f = new Frame(*db, dir);
            SetTopWindow(f);
            f->Show();
            return true;
        } catch (const std::exception &e) {
            wxMessageBox("Could not open Timesheet Generator.\n" + W(e.what()), "Startup error",
                         wxOK | wxICON_ERROR);
            return false;
        }
    }
};
} // namespace
wxIMPLEMENT_APP(App);
