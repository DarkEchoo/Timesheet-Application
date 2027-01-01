"""Read the actual exported spreadsheet and CSV with the Python standard library."""
import csv
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET
from pathlib import Path
from zipfile import ZipFile


def cells(path):
    with ZipFile(path) as book:
        assert book.testzip() is None
        sheet = ET.fromstring(book.read('xl/worksheets/sheet1.xml'))
        assert not sheet.findall('.//{*}f'), "User input became a formula"
        return {cell.attrib['r']: cell.findtext('{*}v') for cell in sheet.iterfind('.//{*}c')}


with tempfile.TemporaryDirectory() as folder:
    subprocess.run([sys.argv[1], folder], check=True)
    data = Path(folder)
    standard = cells(data / 'standard.xlsx')
    admin = cells(data / 'admin.xlsx')
    assert 'L1' in standard and not any(k[0] in 'MNO' for k in standard)
    assert float(admin['M2']) == 25 and float(admin['M3']) == 30
    assert float(admin['N2']) == 200 and float(admin['O3']) == 440
    assert float(admin['L6']) == 0 and float(admin['L7']) == 8
    assert float(admin['K8']) == 56 and float(admin['O8']) == 1640
    assert float(admin['L9']) == 0 and float(admin['O9']) == 0.17
    with (data / 'hours.csv').open(newline='', encoding='utf-8') as src:
        rows = list(csv.reader(src))
        assert len(rows) == 9 and all(len(row) == 9 for row in rows)
        assert rows[1][1] == "'=1+1"
