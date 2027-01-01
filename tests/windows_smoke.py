"""Run only on a disposable Windows test account with no prior installation."""
import ctypes as ct
import hashlib
import os
import secrets
import sqlite3
import subprocess
import time
from ctypes import wintypes as wt
from pathlib import Path

local = Path(os.environ['LOCALAPPDATA'])
program = local / 'Programs' / 'Timesheet Generator 1.1'
database = local / 'Timesheet Generator' / 'timesheet.db'
if program.exists() or database.parent.exists():
    raise SystemExit('Only run on a clean test account.')
setup = next(Path('downloads').glob('*-Setup.exe')).resolve()
expected = Path('downloads/SHA256SUMS').read_text().split()[0]
assert hashlib.sha256(setup.read_bytes()).hexdigest() == expected
user = ct.WinDLL('user32', use_last_error=True)
callback = ct.WINFUNCTYPE(wt.BOOL, wt.HWND, wt.LPARAM)
user.SendMessageW.argtypes = (wt.HWND, wt.UINT, wt.WPARAM, wt.LPCWSTR)
user.PostMessageW.argtypes = (wt.HWND, wt.UINT, wt.WPARAM, wt.LPARAM)
password = secrets.token_urlsafe(24)


def windows(parent=None):
    result = []

    @callback
    def add(hwnd, param):
        pid = wt.DWORD()
        user.GetWindowThreadProcessId(hwnd, ct.byref(pid))
        if pid.value == app.pid and user.IsWindowVisible(hwnd):
            title = ct.create_unicode_buffer(256)
            kind = ct.create_unicode_buffer(256)
            rect = wt.RECT()
            user.GetWindowTextW(hwnd, title, 256)
            user.GetClassNameW(hwnd, kind, 256)
            user.GetWindowRect(hwnd, ct.byref(rect))
            result.append((rect.top, hwnd, kind.value.lower(), title.value.replace('&', '')))
        return True

    if parent:
        user.EnumChildWindows(parent, add, 0)
    else:
        user.EnumWindows(add, 0)
    return sorted(result)


def find(title, parent=None):
    for _ in range(100):
        if app.poll() is not None:
            raise RuntimeError(f'App exited early with status {app.returncode}')
        for _, h, kind, label in windows(parent):
            if label == title and (not parent or (kind == 'button' and user.IsWindowEnabled(h))):
                return h
        time.sleep(.1)
    raise RuntimeError('Could not find ' + title + ' in ' + str([w[3] for w in windows()]))


def click(parent, title):
    assert user.PostMessageW(find(title, parent), 0xF5, 0, 0)  # BM_CLICK


def submit(title, values, button):
    dlg = find(title)
    edits = [w[1] for w in windows(dlg) if w[2] == 'edit']
    assert len(edits) == len(values)
    for edit, value in zip(edits, values):
        assert user.SendMessageW(edit, 0xC, 0, value)  # WM_SETTEXT
    click(dlg, button)


def check_records():
    assert database.is_file()
    db = sqlite3.connect(database)
    try:
        assert db.execute('PRAGMA integrity_check').fetchone() == ('ok',)
        assert db.execute('SELECT COUNT(*) FROM admin').fetchone() == (1,)
        assert db.execute('SELECT name,id,cents FROM employees').fetchall() == [('Test Person', '001', 2500)]
    finally:
        db.close()


for run in range(3):
    if run in (0, 2):
        subprocess.run([setup, '/S'], check=True, timeout=60)
    app = subprocess.Popen([program / 'TimesheetGenerator.exe'], cwd=local if run else program)
    try:
        main = find('Timesheet Generator')
        if run == 0:
            click(main, 'Set up admin')
            submit('Set up admin', [password, password], 'Create password')
            click(main, '+ Create employee')
            submit('Create employee', ['Test Person', '001', '25.00'], 'Create employee')
        else:
            click(main, 'Admin sign in')
            submit('Admin sign in', [password], 'Sign in')
        find('Sign out', main)
        find('+ Add shift', main)
        assert user.IsWindowEnabled(main), 'Unexpected modal dialog'
        assert user.PostMessageW(main, 0x10, 0, 0)  # WM_CLOSE
        assert app.wait(timeout=10) == 0
        check_records()
        print('Launch', run + 1, 'passed')
    finally:
        if app.poll() is None:
            app.kill()
    if run == 1:
        # NSIS starts a temporary copy so it can remove the original uninstaller.
        # The launcher can exit before that process finishes deleting program files.
        subprocess.run([program / 'Uninstall.exe', '/S'], check=True, timeout=60)
        for _ in range(300):
            if not program.exists():
                break
            time.sleep(.1)
        if program.exists():
            raise RuntimeError('Uninstall left files behind: ' + str(list(program.iterdir())))
        print('Program folder removed')
        check_records()
