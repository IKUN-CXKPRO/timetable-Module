#!/usr/bin/env python3
"""Regression for production course-to-calendar ordering (host, not device)."""
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]

def main():
    with tempfile.TemporaryDirectory(prefix='timetable-calendar-') as tmp:
        executable = str(Path(tmp) / 'sync-order')
        subprocess.run([
            'clang', '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror',
            '-I'+str(ROOT/'services/storage'),
            '-I'+str(ROOT/'platform/abi'),
            '-I'+str(ROOT/'module/timetable/include'),
            str(ROOT/'services/storage/course_table.c'),
            str(ROOT/'verification/calendar/sync_order.c'),
            '-o', executable,
        ],check=True)
        subprocess.run([executable],check=True)

if __name__ == '__main__':
    main()
