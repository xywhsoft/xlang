from pathlib import Path
import shutil
import tempfile
import unittest

from check_xrt_desktop import BINDINGS, copy_lesson, task_result


class DesktopTests(unittest.TestCase):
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
