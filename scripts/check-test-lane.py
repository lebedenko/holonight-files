#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Offline regressions for selection and required-result accounting."""
import importlib.util
import os
from pathlib import Path
import runpy
import tempfile
import subprocess
import sys
import unittest
from unittest.mock import patch

spec = importlib.util.spec_from_file_location('lane', Path(__file__).with_name('test-lane.py'))
lane = importlib.util.module_from_spec(spec)
spec.loader.exec_module(lane)
ISOLATION = str(Path(lane.__file__).with_name('check-smoke-config-isolation.py'))


class LaneTests(unittest.TestCase):
    @patch.dict(os.environ)
    def test_subprocess_timeouts(self):
        with tempfile.TemporaryDirectory() as directory:
            inventory = Path(directory) / 'lanes.json'
            inventory.write_text('{"portable": ["Suite.test"]}')
            args = ['test-lane', '--lane', 'portable', '--framework', 'gtest',
                    '--inventory', str(inventory), '--', 'binary']
            for scale, expected in ((None, (30, 600, 15)), ('5', (150, 3000, 75))):
                with self.subTest(scale=scale), patch('subprocess.run') as run:
                    if scale is None:
                        os.environ.pop('FILES_TEST_TIMEOUT_SCALE', None)
                    else:
                        os.environ['FILES_TEST_TIMEOUT_SCALE'] = scale
                    run.return_value.stdout = 'Suite.\n  test\n'
                    run.return_value.returncode = 0
                    with patch.object(sys, 'argv', args), patch.object(lane, 'verify_report'):
                        self.assertEqual(lane.main(), 0)
                    self.assertEqual([call.kwargs['timeout'] for call in run.call_args_list], list(expected[:2]))
                    run.reset_mock()
                    run.return_value.stdout = '[       OK ] VimModeController.StartsInNormalMode'
                    with patch.object(sys, 'argv', [ISOLATION, 'binary']):
                        runpy.run_path(ISOLATION)
                    self.assertEqual({call.kwargs['timeout'] for call in run.call_args_list}, {expected[2]})

    def test_invalid_timeout_scale(self):
        args = ['test-lane', '--lane', 'portable', '--framework', 'gtest', '--inventory', 'unused', '--', 'binary']
        for scale in ('0', '-1', '1.5', 'invalid'):
            with self.subTest(scale=scale), patch.dict(os.environ, FILES_TEST_TIMEOUT_SCALE=scale):
                with patch.object(sys, 'argv', args), patch('sys.stderr'), self.assertRaises(SystemExit) as error:
                    lane.main()
                self.assertEqual(error.exception.code, 2)
                with patch.object(sys, 'argv', [ISOLATION, 'binary']), self.assertRaisesRegex(SystemExit, 'positive integer'):
                    runpy.run_path(ISOLATION)

    def test_focused_selection_requires_unique_portable_cases(self):
        portable = ['A.one', 'A.two']
        self.assertEqual(lane.focused_selection(portable, ['A.two']), ['A.two'])
        for cases in ([], ['A.one', 'A.one'], ['Host.only'], ['A.*']):
            with self.assertRaises(ValueError):
                lane.focused_selection(portable, cases)

    def test_exhaustive_disjoint_selection(self):
        self.assertEqual(lane.select({'portable': ['A'], 'host': ['B']}, ['A', 'B'], 'host'), ['B'])
        for inventory in ({'portable': ['A'], 'host': ['stale']},
                          {'portable': ['A'], 'host': []},
                          {'portable': ['*'], 'host': ['B']}):
            with self.assertRaises(ValueError):
                lane.select(inventory, ['A', 'B'], 'host')

    def test_unreachable_lane_cannot_hide_cases(self):
        inventory = {'portable': ['A'], 'host': ['B'], 'hots': ['C']}
        with self.assertRaises(ValueError):
            lane.select(inventory, ['A', 'B', 'C'], 'portable')

    def test_gtest_report_matches_selection_exactly(self):
        case = '<testcase classname="Suite" name="test"/>'
        extra = '<testcase classname="Other" name="test"/>'
        with tempfile.TemporaryDirectory() as directory:
            report = Path(directory) / 'result.xml'
            for body in (case + case, case + extra, case.replace('/>', ' status="notrun" result="suppressed"/>')):
                with self.subTest(body=body), self.assertRaises(ValueError):
                    report.write_text('<testsuites>' + body + '</testsuites>')
                    lane.verify_report(report, ['Suite.test'], 'portable', 'gtest')

    def test_host_runtime_is_required_before_starting_tests(self):
        with tempfile.TemporaryDirectory() as directory:
            inventory = Path(directory) / 'lanes.json'
            inventory.write_text('{"portable": ["A"], "host": ["B"]}')
            command = [sys.executable, str(Path(lane.__file__)), '--lane', 'host',
                       '--framework', 'gtest', '--inventory', str(inventory)]
            for runtime in ([], ['--runtime', directory]):
                result = subprocess.run(command + runtime + ['--', '/nonexistent/test-binary'], capture_output=True)
                self.assertEqual(result.returncode, 2)
                self.assertIn(b'Host selection requires --runtime', result.stderr)

    def test_required_execution_cannot_skip_or_disappear(self):
        with tempfile.TemporaryDirectory() as directory:
            report = Path(directory) / 'result.xml'
            for body in ('', '<testcase classname="Suite" name="test"><skipped/></testcase>',
                         '<testcase classname="Suite" name="test"><failure/></testcase>'):
                report.write_text('<testsuites>' + body + '</testsuites>')
                with self.assertRaises(ValueError):
                    lane.verify_report(report, ['Suite.test'], 'host', 'gtest')
                with self.assertRaises(ValueError):
                    lane.verify_report(report, ['Suite.test'], 'portable', 'gtest', require_all=True)
            report.write_text('<testsuites><testcase classname="Suite" name="test"/></testsuites>')
            lane.verify_report(report, ['Suite.test'], 'host', 'gtest')


if __name__ == '__main__':
    unittest.main()
