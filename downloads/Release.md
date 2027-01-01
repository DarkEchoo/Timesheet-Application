Download **Timesheet-Generator-1.1.1-Setup.exe** below for 64-bit Windows. The installer is unsigned.

- Admin setup and employee records persist across launches in the current Windows profile.
- Employee creation selects the new employee immediately. Validation and write failures show an explanation.
- The dashboard includes employee search, shift details and weekly totals. Overlapping entries are rejected.
- Only admin Excel reports show pay. New shifts keep their original hourly rate.
- The app saves local backups before database upgrades, deletions and imports into an existing employee list.

**Before upgrading**, close the app and make a private copy of your records. Open **Timesheet Generator 1.1** from Start after installation.

**From 1.0**, set a new password once. Use **Tools > Import version 1 records** on a copy of employees.txt and the matching _Entries.csv files. The old shortcut still opens 1.0. Records that were never written to disk cannot be recovered. Check totals against any Excel-only changes.

**From 1.1.0**, use **Admin sign in** with your existing password. Earlier shifts use the employee rate available at upgrade. Compare against prior reports.

See the [quick start and migration guide](https://github.com/DarkEchoo/Timesheet-Application/blob/v1.1.1/installer/QuickStart.txt).
