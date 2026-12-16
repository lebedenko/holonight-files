#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Collect independent, non-halting TSan reports for the strict preset's selection."""
from collections import Counter
import json
import os
from pathlib import Path
import re
import shlex
import subprocess

BUILD = Path('build/tsan')
LOGS = BUILD / 'diagnostics'


def output(*command):
    return subprocess.check_output(command, text=True)


def record_stack():
    cache = (BUILD / 'CMakeCache.txt').read_text()
    compiler = re.search(r'^CMAKE_CXX_COMPILER:[^=]+=(.+)$', cache, re.M)[1]
    with (LOGS / 'stack.log').open('w') as log:
        print(output(compiler, '--version'), file=log)
        libraries = set()
        for name in ('files-tsan-controls', 'files-smoke'):
            binary = BUILD / 'tests' / name
            libraries.add(binary)
            links = output('ldd', binary)
            print(binary, links, sep='\n', file=log)
            for path in re.findall(r'=> (/\S+)', links):
                resolved = Path(path).resolve()
                if resolved.name.startswith(('libQt6', 'libholonight')):
                    libraries.add(resolved)
            link = output('ninja', '-C', BUILD, '-t', 'commands', name).splitlines()[-1]
            libraries.update((BUILD / arg).resolve() for arg in shlex.split(link) if arg.endswith('.a'))
        for path in sorted(libraries):
            # Dynamic symbols survive stripping of installed shared libraries.
            flags = ['-D'] if '.so' in path.name else []
            symbols = output('nm', *flags, path)
            evidence = sorted(set(re.findall(r'__tsan_\w+', symbols)))
            print(path, 'TSan symbols:', len(evidence), *evidence[:5], file=log)


def main():
    LOGS.mkdir(exist_ok=True)
    record_stack()
    tests = json.loads(output('ctest', '--preset', 'tsan', '--show-only=json-v1'))['tests']
    env = dict(os.environ, QT_QPA_PLATFORM='offscreen', TSAN_OPTIONS='halt_on_error=0:exitcode=66')
    failed = False
    with (LOGS / 'summary.log').open('w') as summary:
        for test in tests:
            name = test['name']
            path = LOGS / (name + '.log')
            # Running without the preset prevents its strict environment overriding ours.
            with path.open('w') as log:
                result = subprocess.run(['ctest', '--test-dir', BUILD, '--no-tests=error', '-V',
                                         '-R', '^' + re.escape(name) + '$'],
                                        env=env, stdout=log, stderr=subprocess.STDOUT)
            reports = Counter(re.findall(r'(?:WARNING|FATAL): ThreadSanitizer: (.+?)(?: \(pid=\d+\))?$',
                                         path.read_text(errors='replace'), re.M))
            line = f'{name} ctest={result.returncode} reports={dict(reports)}'
            print(line, flush=True)
            print(line, file=summary)
            failed |= bool(result.returncode or reports)
    return int(failed or not tests)


if __name__ == '__main__':
    raise SystemExit(main())
