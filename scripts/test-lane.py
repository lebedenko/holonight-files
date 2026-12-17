#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Run an exhaustive, disjoint test selection; reject stale entries and host skips."""
import argparse
import fnmatch
import json
import os
from pathlib import Path
import re
import subprocess
import tempfile
import xml.etree.ElementTree as ET


def select(inventory, names, lane):
    unknown = set(inventory) - {'portable', 'host'}
    if unknown:
        raise ValueError(f'Unknown test lanes: {unknown}')
    owners = {name: [] for name in names}
    for group, patterns in inventory.items():
        for pattern in patterns:
            matches = [name for name in names if fnmatch.fnmatchcase(name, pattern)]
            if not matches:
                raise ValueError(f'Stale {group} selection: {pattern}')
            for name in matches:
                owners[name].append(group)
    invalid = {name: groups for name, groups in owners.items() if len(groups) != 1}
    if invalid:
        raise ValueError(f'Unassigned or overlapping tests: {invalid}')
    selected = [name for name, groups in owners.items() if groups == [lane]]
    if not selected:
        raise ValueError(f'Empty {lane} selection')
    return selected


def focused_selection(portable, requested):
    if not requested or len(requested) != len(set(requested)) or not set(requested) <= set(portable):
        raise ValueError(f'Expected unique portable cases, got {requested}')
    return requested


def verify_report(report, selected, lane, framework, *, require_all=False):
    tree = ET.parse(report)
    cases = tree.findall('.//testcase')
    if framework == 'gtest':
        executed = {case.get('classname', '') + '.' + case.get('name', '') for case in cases}
        if len(cases) != len(executed) or executed - set(selected):
            raise ValueError('Duplicate or unexpected GoogleTest results')
        if any(case.get('status') == 'notrun' for case in cases):
            raise ValueError('Selected GoogleTest case did not run')
    else:
        executed = {case.get('name', '').split('(')[0] for case in cases}
    if not set(selected) <= executed:
        raise ValueError(f'Incomplete execution: {set(selected) - executed}')
    if (lane == 'host' or require_all) and any(
            case.find('skipped') is not None or case.get('status') == 'notrun' for case in cases):
        raise ValueError(f'Required {lane} test skipped')
    if tree.findall('.//failure') or tree.findall('.//error'):
        raise ValueError('Failed test report')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--lane', choices=['portable', 'host'], required=True)
    parser.add_argument('--inventory', type=Path, required=True)
    parser.add_argument('--framework', choices=['gtest', 'qt'], required=True)
    parser.add_argument('--portable-case', action='append')
    parser.add_argument('--runtime', type=Path)
    parser.add_argument('command', nargs=argparse.REMAINDER)
    args = parser.parse_args()
    command = args.command[1:] if args.command[:1] == ['--'] else args.command
    if not command:
        parser.error('Executable required')
    if args.lane == 'host' and (args.runtime is None or not (args.runtime / 'manifest.json').is_file()):
        parser.error('Host selection requires --runtime with manifest.json')
    timeout_scale = os.environ.get('FILES_TEST_TIMEOUT_SCALE', '1')
    if not re.fullmatch(r'[1-9][0-9]*', timeout_scale):
        parser.error('FILES_TEST_TIMEOUT_SCALE must be a positive integer')
    with tempfile.TemporaryDirectory(prefix='consumer-environment-') as isolated:
        return run_lane(args, command, int(timeout_scale), Path(isolated))


def run_lane(args, command, timeout_scale, isolated):
    os.environ.update(QT_QPA_PLATFORM='offscreen', QT_QUICK_BACKEND='software', QT_QPA_PLATFORMTHEME='')
    for key in ('CONFIG', 'CACHE', 'DATA', 'STATE'):
        os.environ['XDG_' + key + '_HOME'] = str(isolated / key.lower())
    listing = subprocess.run(command + (['--gtest_list_tests'] if args.framework == 'gtest' else ['-functions']),
                             check=True, stdout=subprocess.PIPE, text=True, timeout=30 * timeout_scale).stdout
    names = []
    suite = ''
    for line in listing.splitlines():
        line = line.split('#', 1)[0].rstrip()
        if args.framework == 'qt':
            if line.endswith('()'):
                names.append(line[:-2])
        elif line and not line.startswith(' '):
            suite = line
        elif line.strip() and suite.endswith('.'):
            names.append(suite + line.strip())
    inventory = json.loads(args.inventory.read_text())
    selected = select(inventory, names, args.lane)
    if args.portable_case:
        if args.lane != 'portable':
            raise ValueError('Host acceptance must run the complete selection')
        selected = focused_selection(selected, args.portable_case)
    print(f'{args.lane}: {len(selected)} tests; '
          f'{len(names) - len(selected)} tests excluded', flush=True)
    if args.lane == 'portable':
        print('Container/portable success is not isolated runtime acceptance; run task test:isolated.', flush=True)
    with tempfile.TemporaryDirectory(prefix='consumer-tests-') as temporary:
        report = Path(temporary) / 'results.xml'
        if args.framework == 'gtest':
            options = ['--gtest_filter=' + ':'.join(selected), '--gtest_output=xml:' + str(report)]
        else:
            options = selected + ['-o', str(report) + ',xunitxml', '-o', '-,txt']
        if args.lane == 'host':
            options += ['--image-runtime', str(args.runtime.resolve())]
        result = subprocess.run(command + options, timeout=600 * timeout_scale)
        if result.returncode:
            return result.returncode
        verify_report(report, selected, args.lane, args.framework, require_all=bool(args.portable_case))
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
