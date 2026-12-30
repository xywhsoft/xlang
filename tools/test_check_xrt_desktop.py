import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

from check_xrt_desktop import BINDINGS, ROOT, copy_lesson, run_case, select_lessons, task_result


class DesktopTests(unittest.TestCase):
    def test_select_runnable_programs_excludes_helpers_and_paths(self):
        self.assertEqual(len(select_lessons(None)), 25)
        for key in ("xtp/interop/ws_write.xl", "xmqtt/forward_a_local_mqtt_message_over_tls.xl"):
            name, filename = key.split("/", 1)
            self.assertEqual(select_lessons(key), {name: filename})
        for bad in ("xtp", "xws-client/loopback_peer.xl", "xtp/../ws_write.xl", "fake/test.xl", ""):
            with self.subTest(key=bad), self.assertRaisesRegex(ValueError, "unknown runnable"):
                select_lessons(bad)

    def test_invalid_frame_bound_before_creating_evidence(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            for value in (0, 59, True, 60.5, 10001, 2**31):
                with self.assertRaisesRegex(ValueError, "frame count"):
                    run_case(root, "xtp", root / "proof", {}, fixed_frames=value)
            self.assertFalse((root / "proof").exists())

    @unittest.skipUnless(os.name == "nt", "Windows GUI process job")
    def test_process_job_closes_descendants_on_exit_and_timeout(self):
        from xrt_gui_process import run_hidden, task_workspace

        # The long-lived child holds an exclusive file descriptor and inherits
        # both output streams. The directory must be removable on either exit.
        child = ("from pathlib import Path\nimport time\n"
                 "with Path('held').open('wb') as f:\n"
                 "    Path('ready').touch()\n"
                 "    time.sleep(90)\n")
        script = ("import subprocess, sys, time\nfrom pathlib import Path\n"
                  "subprocess.Popen([sys.executable, '-I', '-c', sys.argv[1]])\n"
                  "while not Path('ready').exists(): time.sleep(.01)\n"
                  "print('started', flush=True)\n"
                  "print('diagnostic', file=sys.stderr, flush=True)\n"
                  "if sys.argv[2] == 'timeout': time.sleep(90)\n"
                  "sys.exit(7)\n")
        with tempfile.TemporaryDirectory() as parent:
            for mode in ("done", "timeout"):
                with self.subTest(mode=mode), task_workspace(parent) as temp:
                    cwd = Path(temp).resolve()
                    args = [sys.executable, "-I", "-c", script, child, mode]
                    if mode == "timeout":
                        with self.assertRaises(subprocess.TimeoutExpired) as caught:
                            run_hidden(args, cwd=cwd, env=os.environ.copy(), timeout=10)
                        self.assertEqual(caught.exception.cmd, args)
                    else:
                        result = run_hidden(args, cwd=cwd, env=os.environ.copy(), timeout=30)
                        self.assertEqual(result.returncode, 7)
                        self.assertEqual(result.stdout.strip(), b"started")
                        self.assertEqual(result.stderr.strip(), b"diagnostic")
                    self.assertTrue((cwd / "ready").exists())
                self.assertFalse(cwd.exists())

    def test_only_evidence_survives_each_gui_task(self):
        for outcome in ("ok", "failed", "timeout", "fixed", "short", "unfinished"):
            with self.subTest(outcome=outcome), tempfile.TemporaryDirectory() as temp:
                root = Path(temp).resolve()
                package = "xws-client"
                shutil.copytree(BINDINGS / package / "examples", root / "extlibs" / package / "examples")
                work = root / "proof"
                original = {"TEMP": "original"}
                calls = []
                bound = 3600 if outcome in ("fixed", "short", "unfinished") else None

                def execute(args, *, cwd, env, timeout, **kwargs):
                    calls.append(cwd)
                    self.assertEqual("--wait-task" in args, bound is None)
                    self.assertEqual(args[args.index("--frames") + 1], str(bound or 60))
                    self.assertEqual(timeout, 240)
                    self.assertEqual(cwd.parent, work)
                    self.assertEqual({env[k] for k in ("TMP", "TMPDIR", "TEMP")}, {str(cwd / "tmp")})
                    source = args[args.index("--open-file") + 1]
                    self.assertTrue(source.is_file() and source.is_relative_to(cwd))
                    (cwd / "tmp/compiler.o").touch()
                    (source.parent / "build").mkdir()
                    if outcome == "timeout":
                        raise subprocess.TimeoutExpired(args, timeout)
                    image = args[args.index("--screenshot") + 1]
                    image.write_bytes(b"\x89PNG\r\n\x1a\n" + bytes(8) + struct.pack(">II", 1280, 820))
                    log = ("Task #1: state=3 built=1 ran=1 code=0 tested=0 kind=1 \n"
                           f"Task target: {source.name}\n"
                           "xlang IDE: rendered 60 frames; windows=1; C and xlang registered\n")
                    if bound and outcome != "short":
                        log = log.replace("60 frames", "3600 frames")
                    if outcome == "unfinished":
                        log = log.replace("state=3", "state=1")
                    return subprocess.CompletedProcess(args, int(outcome == "failed"), log.encode(), b"")

                with patch("check_xrt_desktop.run_hidden", side_effect=execute):
                    if outcome in ("ok", "fixed"):
                        result = run_case(root, package, work, original, timeout=240, fixed_frames=bound)
                        self.assertEqual(result["frames"], bound or 60)
                    else:
                        error = subprocess.TimeoutExpired if outcome == "timeout" else ValueError
                        with self.assertRaises(error):
                            run_case(root, package, work, original, timeout=240, fixed_frames=bound)
                self.assertEqual(len(calls), 1)
                self.assertFalse(calls[0].exists())
                expected = set() if outcome == "timeout" else {"stdout.log", "stderr.log", "view.png"}
                self.assertEqual({p.name for p in work.iterdir()}, expected)
                self.assertEqual(original, {"TEMP": "original"})

    def test_requires_one_completed_task_for_the_requested_file(self):
        log = ("Task #1: state=3 built=1 ran=1 code=0 tested=0 kind=1 \r\n"
               "Task target: inspect_multipart.xl\r\n"
               "xlang IDE: rendered 103 frames; windows=18 panes=2; C and xlang registered\r\n")
        self.assertEqual(task_result(log, "inspect_multipart.xl"), 103)
        for before, after in (("state=3", "state=1"), ("built=1", "built=0"), ("ran=1", "ran=0"),
                              ("code=0", "code=2"), ("kind=1", "kind=2"), ("103", "3"),
                              ("inspect_multipart.xl", "other.xl"), ("Task #", "#")):
            with self.subTest(before=before), self.assertRaises(ValueError):
                task_result(log.replace(before, after), "inspect_multipart.xl")
        with self.assertRaises(ValueError):
            task_result(log + log, "inspect_multipart.xl")

    def test_native_mqtt_lesson_copies_only_its_reviewed_tls_fixture(self):
        name = "forward_a_local_mqtt_message_over_tls.xl"
        helper = ROOT / "examples/learn/stdlib/21-tls/tls_lesson_identity.xl"
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            location = root / "extlibs/xmqtt/examples"
            location.mkdir(parents=True)
            shutil.copyfile(BINDINGS / "xmqtt/hosted/examples" / name, location / name)
            shutil.copyfile(helper, location / helper.name)
            (location / "unrelated.xl").touch()
            entry = copy_lesson(root, "xmqtt", root / "work", filename=name)
            self.assertEqual(entry.name, name)
            self.assertEqual({p.name for p in entry.parent.iterdir()}, {name, helper.name})
            (location / helper.name).write_text("// stale", encoding="utf8")
            with self.assertRaisesRegex(ValueError, "unexpected lesson"):
                copy_lesson(root, "xmqtt", root / "stale", filename=name)
            (location / helper.name).unlink()
            with self.assertRaisesRegex(ValueError, "missing example"):
                copy_lesson(root, "xmqtt", root / "missing", filename=name)

    def test_transitive_cross_package_helpers_keep_layout(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            group = "xws-group/examples/"
            main = "broadcast_over_loopback.xl"
            peer = "xws-client/examples/loopback_peer.xl"
            expected = {group + main, group + "loopback_members.xl", peer}
            for key in expected:
                target = root / "extlibs" / key
                target.parent.mkdir(parents=True, exist_ok=True)
                shutil.copyfile(BINDINGS / key, target)
            out = root / "copy"
            entry = copy_lesson(root, "xws-group", out, filename=main)
            self.assertEqual(entry, out / group / main)
            self.assertEqual({p.relative_to(out).as_posix() for p in out.rglob("*.xl")}, expected)
            (root / "extlibs" / peer).write_bytes(b"// stale")
            with self.assertRaisesRegex(ValueError, "unexpected lesson"):
                copy_lesson(root, "xws-group", root / "stale", filename=main)
            self.assertFalse((root / "stale").exists())
            with self.assertRaises(ValueError):
                copy_lesson(root, "xws-group", root / "escape", filename="../../other.xl")

    def test_reviewed_websocket_peer_and_entry_only(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            location = root / "extlibs/xws-client/examples"
            shutil.copytree(BINDINGS / "xws-client/examples", location)
            entry = copy_lesson(root, "xws-client", root / "work")
            self.assertEqual(entry.name, "connect_synchronously.xl")
            self.assertEqual({p.name for p in entry.parent.iterdir()}, {entry.name, "loopback_peer.xl"})
            (location / "loopback_peer.xl").write_text("// different", "utf8")
            with self.assertRaisesRegex(ValueError, "unexpected lesson"):
                copy_lesson(root, "xws-client", root / "bad")


if __name__ == "__main__":
    unittest.main()
