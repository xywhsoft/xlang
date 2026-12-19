"""Controller tests. No user-provided package code is run on the host."""
from hashlib import sha256
from io import BytesIO
import json
from pathlib import Path
import subprocess
import tempfile
import unittest
from unittest.mock import patch
from zipfile import ZipFile

import xlpm_verify_node as node

IMAGE = "xlpm/verify@sha256:" + "1"*64


def sample(targets=node.TARGETS):
    raw = BytesIO()
    with ZipFile(raw, "w") as z:
        z.writestr("xlang.package.json", json.dumps(dict(targets=targets, artifact=dict(cSources=["unit.c"]))))
        z.writestr("unit.c", "int fixture;")
    return raw.getvalue()


def link(target):
    return subprocess.CompletedProcess([], 0, json.dumps(dict(target=target, artifact="a"*64,
                                                             plan="b"*64,lock="c"*64)).encode())


class Node(unittest.TestCase):
    @patch("xlpm_verify_node.subprocess.run")
    def test_container_contract(self, run):
        compile(node.GUEST, "<worker>", "exec")
        run.side_effect = [link(t) for t in node.TARGETS]
        raw = sample()
        report = node.qualify(raw, IMAGE)
        self.assertEqual(report["sha256"], sha256(raw).hexdigest())
        self.assertEqual(report["image"], "1"*64)
        self.assertEqual([b["target"] for b in report["builds"]], list(node.TARGETS))
        self.assertEqual(run.call_count, 3)
        for target, request in zip(node.TARGETS, run.call_args_list):
            cmd = request.args[0]
            self.assertEqual(cmd[-1], target)
            self.assertEqual(request.kwargs["input"], raw)
            self.assertNotIn("shell", request.kwargs)
            for option in [IMAGE, "--network=none","--read-only","--cap-drop=ALL","--rm",
                           "--user=65534:65534","--pull=never","--security-opt=no-new-privileges",
                           "--memory=2g","--pids-limit=128","--cpus=2"]:
                self.assertIn(option, cmd)
            self.assertFalse(set(cmd) & {"-v","--mount","--env-file","--privileged"})

    @patch("xlpm_verify_node.subprocess.run")
    def test_bad_request(self, run):
        for raw, image in [(sample(),"xlpm:latest"),(sample([]),IMAGE),
                           (sample(["win_x64","win_x64"]),IMAGE),(sample(["bogus"]),IMAGE),
                           (b"a"*(node.LIMIT+1),IMAGE)]:
            with self.assertRaises(ValueError):
                node.qualify(raw, image)
        run.assert_not_called()

    @patch("xlpm_verify_node.subprocess.run")
    def test_fail_closed(self, run):
        with tempfile.TemporaryDirectory() as directory:
            package = Path(directory)/"current.xlpkg"
            report = Path(directory)/"link.json"
            package.write_bytes(sample())
            for failure, error in [(link("win_x64"),ValueError),(FileNotFoundError(),FileNotFoundError),
                                   (subprocess.CompletedProcess([],3,b"",b"no link"),RuntimeError),
                                   (subprocess.TimeoutExpired("docker",950),subprocess.TimeoutExpired)]:
                run.side_effect = [link("win_x64"), failure]
                with self.assertRaises(error):
                    node.generate(package, IMAGE, report)
                self.assertFalse(report.exists())
            report.write_bytes(b"existing")
            run.side_effect = [link(t) for t in node.TARGETS]
            with self.assertRaises(FileExistsError):
                node.generate(package, IMAGE, report)
            self.assertEqual(report.read_bytes(), b"existing")


if __name__ == "__main__":
    unittest.main()
