"""Exercise the HTTP adapter with deterministic array, allocator and queue failures."""

import os
from pathlib import Path
import shutil
import subprocess
from tempfile import TemporaryDirectory
import unittest


ROOT = Path(__file__).resolve().parents[1]


class ResponseVectors(unittest.TestCase):
    @unittest.skipUnless(shutil.which("gcc"), "requires a C compiler")
    def test_sparse_segments_and_release_on_failure(self):
        wire = ROOT / "lib/bindings/xhttp-server/native/wire.c"
        code = wire.read_text(encoding="utf8")
        # Preserve the actual adapter bodies. Only the runtime and transport are simulated.
        functions = []
        for signature in ("static void undoRefs(", "int xl6HttpRawRefs("):
            self.assertEqual(code.count(signature), 1)
            start = code.index(signature)
            functions.append(code[start:code.index("\n}", start) + 2])

        with TemporaryDirectory(prefix="http-vectors-") as scratch:
            work = Path(scratch)
            env = dict(os.environ, TEMP=scratch, TMP=scratch, TMPDIR=scratch)
            (work / "response_vectors.inc").write_text("\n".join(functions), encoding="utf8")
            image = work / ("check.exe" if os.name == "nt" else "check")
            command = ["gcc", "-std=c11", "-Wall", "-Wextra", "-Werror", "-O2", "-I", work,
                       ROOT / "test/xrt/http_raw_refs.c", "-o", image]
            subprocess.run(command, env=env, cwd=work, timeout=90, check=True)
            subprocess.run([image], env=env, cwd=work, timeout=30, check=True)


if __name__ == "__main__":
    unittest.main()
