"""Exercise the independent book service and the MCP runner's cleanup paths."""

import json
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

import check_xwork_mcp as mcp


class BookService(unittest.TestCase):
    def setUp(self):
        temp = TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.lesson = mcp.PACKAGE / "examples/mcp_stdio_count.xl"
        self.cli = self.root / "sdk/xl"

    def exchange(self, command, **options):
        root = options["cwd"]
        self.assertEqual(command, [root / "xl", "run", root / self.lesson.name,
                                   "-DXWORK_BOOK_SERVICE", "--", "--book-service"])
        self.assertEqual(mcp.digest(command[2]), mcp.digest(self.lesson))
        self.assertFalse((root / "extlibs").exists())
        self.assertFalse(any(k.startswith(("XLANG_", "XL6_")) for k in options["env"]))
        messages = [json.loads(line) for line in options["input"].splitlines()]
        self.assertEqual([row["method"] for row in messages],
                         ["initialize", "notifications/initialized", "tools/list", "tools/call"])
        self.assertNotIn("id", messages[1])
        self.assertEqual(messages[-1]["params"]["name"], "count")
        replies = [{"protocolVersion": messages[0]["params"]["protocolVersion"]},
                   {"tools": [{"name": "count"}]},
                   {"content": [{"type": "text", "text": "three books"}], "isError": False}]
        stdout = "".join(json.dumps(dict(jsonrpc="2.0", id=i, result=result)) + "\n"
                         for i, result in enumerate(replies, 1))
        return subprocess.CompletedProcess(command, 0, stdout, "")

    @patch("check_xrt_examples.stage_toolchain")
    def test_service_isolated_from_the_client(self, stage):
        with patch.dict(mcp.os.environ, XLANG_PACKAGE_PATH="caller", XL6_ROOT="other"), \
                patch.object(mcp.subprocess, "run", side_effect=self.exchange):
            report = mcp.verify_book_service(self.cli, self.lesson, self.root)
        self.assertEqual(report["source"], mcp.digest(self.lesson))
        self.assertFalse(stage.call_args.args[1].exists())

    @patch("check_xrt_examples.stage_toolchain")
    def test_reject_unexpected_reply_and_timeouts(self, stage):
        for response, failure in [(subprocess.CompletedProcess([], 0, "", ""), ValueError),
                                  (subprocess.TimeoutExpired("xl", 180), subprocess.TimeoutExpired)]:
            with patch.object(mcp.subprocess, "run", side_effect=[response]):
                with self.assertRaises(failure):
                    mcp.verify_book_service(self.cli, self.lesson, self.root)
            self.assertFalse(stage.call_args.args[1].exists())


if __name__ == "__main__":
    unittest.main()
