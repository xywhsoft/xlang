"""Diagnostics shared by the XRT package qualification tools."""

import os
from pathlib import Path
import subprocess
import sys
import unittest
from unittest.mock import patch

from check_xjwt import run


class ToolOutputTests(unittest.TestCase):
    def command(self, code, expected=None):
        return run([sys.executable, "-B", "-c", code], Path.cwd(), os.environ.copy(), expected)

    def test_silent_exit_records_status_and_empty_streams(self):
        with self.assertRaises(RuntimeError) as caught:
            self.command("raise SystemExit(3)")
        text = str(caught.exception)
        self.assertIn("exit 3", text)
        self.assertIn("stdout: ''", text)
        self.assertIn("stderr: ''", text)
        self.assertNotIn("stdout mismatch", text)
        if os.name == "nt":
            self.assertIn("0x00000003", text)

    def test_successful_process_with_missing_output(self):
        with self.assertRaisesRegex(RuntimeError, "exit 0, stdout mismatch, expected 'ready'"):
            self.command("pass", "ready")

    def test_separate_streams_and_embedded_line_breaks(self):
        code = "import sys; print('one'); print('two'); print('three', file=sys.stderr)"
        with self.assertRaises(RuntimeError) as caught:
            self.command(code, "other")
        self.assertIn(r"stdout: 'one\ntwo\n'", str(caught.exception))
        self.assertIn(r"stderr: 'three\n'", str(caught.exception))
        self.assertEqual(self.command(code, "one\ntwo"), "one\ntwo")

    def test_empty_stdout_and_unchecked_output(self):
        self.assertEqual(self.command("pass", ""), "")
        self.assertEqual(self.command("print('  ready  ')"), "ready")

    def test_timeout_propagates(self):
        with patch("check_xjwt.subprocess.run", side_effect=subprocess.TimeoutExpired("xl", 60)):
            with self.assertRaises(subprocess.TimeoutExpired):
                self.command("pass")
