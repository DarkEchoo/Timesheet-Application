# Timesheet Generator

[**Download Timesheet Generator 1.1.1 for Windows x64**](https://github.com/DarkEchoo/Timesheet-Application/raw/refs/heads/main/downloads/Timesheet-Generator-1.1.1-Setup.exe) · [Quick start](installer/QuickStart.txt) · [SHA-256 checksum](downloads/SHA256SUMS)

Track work at multiple locations and export employee hours to CSV or Excel. The installer runs for the current Windows account without administrator elevation. Use the download above. The older 1.0.0 release can fail to save a password or employee when launched from a protected directory.

## Start or upgrade

1. Close Timesheet Generator and back up existing records. Run the installer and open **Timesheet Generator 1.1** from Start.
2. On a new profile, choose **Set up admin** once. After restarting, choose **Admin sign in** to manage employees. If you already use 1.1.0, sign in with your existing password. Each Windows account has separate records.
3. Choose **+ Create employee**, enter a name, unique ID and hourly rate, then save. The form closes and selects the new employee. Add a shift and check the net hours.
4. Export all shifts for the selected employee. Standard mode supports time entry and hours-only reports. Only admin Excel exports include hourly rates and base pay. Sign out before leaving the computer.

### Moving from 1.0

Copy `employees.txt` and matching `Name_Entries.csv` files together. Look in the old application folder, the shortcut's **Start in** directory and `%LOCALAPPDATA%\VirtualStore`. Keep the originals. Set a fresh password, then choose **Tools > Import version 1 records** and select the copied folder. The old password is never imported.

Check for missing CSVs before accepting empty profiles. Duplicate IDs, ambiguous names, inconsistent times and invalid rows cancel the batch. Reconcile the totals against original records, including any edits made only in Excel. Records that never reached disk cannot be recovered by this importer.

### Pay and scheduling

Each shift stores its hourly rate when saved. Rate changes apply to new shifts. Upgraded or imported shifts use the rate available at migration, so compare those entries against earlier reports. Weeks start Sunday. Overtime is shown separately after 40 hours. Base pay excludes premiums and rounds to cents per shift. This is a time tracker, not a payroll calculator.

Use up to six non-overlapping locations per same-day shift. Enter one lunch deduction in minutes. For five or more hours, include a break. For shorter shifts enter 0 to 30 minutes. Overnight intervals are unsupported.

## Data and recovery

The app uses SQLite in `%LOCALAPPDATA%\Timesheet Generator\timesheet.db` regardless of the launch directory. Uninstall keeps this folder. **Tools > Back up database** creates a snapshot under **Backups**. The app also backs up before schema upgrades, deletions and imports into a populated database.

Keep a separate private backup. To restore, close the app, move the entire data folder to a safe location, recreate the folder and copy a known-good snapshot into it as `timesheet.db`. Reopen and check records with the password used at backup time. Keep the original folder until verification is complete.

Use a trusted Windows account. The admin password controls actions inside the app. Local files, backups and exports are unencrypted. Never commit personal data or passwords. Change any password previously stored in a public config file.

## Development

Open the repository as a CMake project. The former machine-specific Visual Studio project and generated dependencies have been retired. The desktop entry point is [TimeSheetApp.cpp](WXTest/TimeSheetApp.cpp). [Store.h](WXTest/Store.h) handles SQLite transactions, backups and password verification. [Records.h](WXTest/Records.h) handles imports and reporting.

## Building

For Windows use a C++17 compiler, wxWidgets 3.2 (Unicode), SQLite, libxlsxwriter, a Windows SDK and CMake. One development option is Visual Studio 2022 with the C++ workload and vcpkg. From a Developer PowerShell with VCPKG_ROOT set, configure and test with the following commands.

~~~powershell
cmake -S . -B build -A x64 "-DCMAKE_TOOLCHAIN_FILE=$env:VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake"
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
~~~

A vcpkg build may require different DLLs than the supplied release. Check its runtime dependencies before packaging. The installer recipe targets the supplied cross-build layout specifically. Do not reuse that file list for a different toolchain without updating it.

The distributed build used GCC 14 MinGW-w64 posix x64 and a static wxWidgets 3.2.8 build with builtin PNG/zlib. The wx build required including wx/scopedptr.h in src/msw/dib.cpp. See installer/cross-build.sh for flags. DLLs are from MSYS2 UCRT64 SQLite 3.55.0, libxlsxwriter 1.2.5 and zlib 1.4. Build the installer with NSIS 3.11. The binary is unsigned.

## Verification

On Ubuntu 24.04 install `libwxgtk3.2-dev libsqlite3-dev libxlsxwriter-dev libssl-dev cmake g++ python3`. Run the following from the project root.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel 2
ctest --test-dir build --output-on-failure
sha256sum -c downloads/SHA256SUMS
```

Storage tests cover reopen, password changes, duplicates, shift overlap, invalid dates, migration, backups, failed imports and damaged metadata. Python 3.8+ enables the Excel and CSV checks. On a disposable, clean Windows account, `python tests/windows_smoke.py` exercises the bundled installer, password setup, employee creation, restart, uninstall and reinstall. It deliberately refuses to run over an existing profile.

[Project license](LICENSE) · [Third-party notices](installer/Notices.txt)
