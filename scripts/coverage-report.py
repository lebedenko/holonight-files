#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Run the portable suite with fresh profiles and report only Files C++ sources."""
import os
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
build = root / 'build/coverage'
profile = build / 'files.profdata'
with tempfile.TemporaryDirectory(dir=build) as raw:
    env = dict(os.environ, LLVM_PROFILE_FILE=f'{raw}/%m-%p.profraw')
    tests = subprocess.run(['ctest', '--preset', 'coverage'], cwd=root, env=env)
    subprocess.run(['llvm-profdata', 'merge', '-sparse', raw, '-o', profile], check=True)

objects = [build / 'apps/files/hn-files']
objects.extend(build / 'tests' / name for name in (
    'files-smoke', 'files-unknown-dimensions', 'files-fsops-smoke',
    'files-fsops-window-smoke', 'files-memory-benchmark'))
sources = sorted(path for path in (root / 'apps/files').rglob('*')
                 if path.suffix in ('.cpp', '.h'))
args = [objects[0], *(f'-object={obj}' for obj in objects[1:]),
        f'-instr-profile={profile}', '-sources', *sources]
with (build / 'coverage.txt').open('w') as output:
    subprocess.run(['llvm-cov', 'report', *args], stdout=output, check=True)
subprocess.run(['llvm-cov', 'show', '-format=html', f'-output-dir={build / "html"}',
                *args], check=True)
print((build / 'coverage.txt').read_text())
print(build / 'html/index.html')
raise SystemExit(tests.returncode)
