"""验证嵌套 VFS 只引用本次输出目录，不回退到默认构建目录。"""

from pathlib import Path
import hashlib
import tempfile
import unittest

import gen_tcc_vfs_resources as vfs
from precompile_builtin import validate_trimmed_profiles
from precompile_builtin_successor import flags_for


class OutputDirectoryTests(unittest.TestCase):
    def test_typed_async_rebuild_and_reuse(self):
        with tempfile.TemporaryDirectory(prefix="xl-vfs-async-") as directory:
            root = Path(directory)
            catalog = root / "src/compile/xl6_typed_async.inc"
            catalog.parent.mkdir(parents=True)
            catalog.write_text('XL6_TYPED_ASYNC_OBJECT(CAPTURE, "src/runtime/xl6_capture.c", D(), {NULL})\n'
                               'XL6_TYPED_ASYNC_OBJECT(OWNERSHIP_CATALOG, "src/runtime/xl6_ownership_catalog.c", D(), {NULL})')
            normal = dict(virtual="__xl_objects/static-compiler/src/runtime/xl6_capture.c.o")
            typed = dict(virtual="__xl_objects/typed-async/src/runtime/xl6_capture.c.o")
            generator = dict(virtual="__xl_objects/typed-generator/src/runtime/xl6_capture.c.o")
            full_catalog, async_catalog, byte_catalog = [
                dict(virtual=f"__xl_objects/{profile}/src/runtime/xl6_ownership_catalog.c.o")
                for profile in ("static-compiler", "typed-async", "typed-bytes")]
            objects = [normal, typed, generator, full_catalog, async_catalog, byte_catalog]
            manifest = dict(schema=1, flags=[], objects=objects)
            validate_trimmed_profiles(root, manifest)
            self.assertEqual(flags_for(manifest, normal), ["-DXL_STATIC_EMBED"])
            flags = flags_for(manifest, typed)
            self.assertEqual(flags, ["-DXL_STATIC_EMBED", "-DXL6_TYPED_ASYNC"])
            narrow_flags = flags_for(manifest, generator)
            self.assertEqual(narrow_flags, flags + ["-DXL6_CAPTURE_NO_FUTURE"])
            byte_flags = flags_for(manifest, byte_catalog)
            self.assertEqual(byte_flags, ["-DXL_STATIC_EMBED", "-DXL6_BYTE_OWNERS"])
            for i in range(len(objects)):
                with self.assertRaises(ValueError):
                    validate_trimmed_profiles(root, dict(manifest, objects=objects[:i] + objects[i+1:]))
            for row in (typed, generator, async_catalog, byte_catalog):
                with self.assertRaises(ValueError):
                    validate_trimmed_profiles(root, dict(manifest, objects=objects + [row]))
            typed["compileFlags"] = flags
            generator["compileFlags"] = narrow_flags
            async_catalog["compileFlags"] = flags
            byte_catalog["compileFlags"] = byte_flags
            validate_trimmed_profiles(root, dict(manifest, schema=2))
            for row, invalid in ((typed, flags_for(manifest, normal)), (typed, narrow_flags), (generator, flags),
                                 (byte_catalog, flags), (async_catalog, byte_flags), (byte_catalog, flags + byte_flags)):
                previous = row["compileFlags"]
                row["compileFlags"] = invalid
                with self.assertRaises(ValueError):
                    validate_trimmed_profiles(root, dict(manifest, schema=2))
                row["compileFlags"] = previous

    def test_trimmed_profile_reuse_requires_the_same_implementation(self):
        with tempfile.TemporaryDirectory(prefix="xl-vfs-profile-") as directory:
            root = Path(directory)
            recipe = root / "tools/xrt-profiles/console.c"
            recipe.parent.mkdir(parents=True)
            recipe.write_bytes(b"#define XRT_MODULE_CONSOLE\r\n")
            digest = hashlib.sha256(b"#define XRT_MODULE_CONSOLE\n").hexdigest()
            row = dict(product="xrt", recipe=recipe.name, recipeSha256=digest,
                       virtual=f"__xl_objects/trimmed-native/{digest}.o")
            manifest = dict(target="win64", objects=[row])
            validate_trimmed_profiles(root, manifest)
            with self.assertRaises(ValueError):
                validate_trimmed_profiles(root, dict(manifest, objects=[row, row]))
            with self.assertRaises(ValueError):
                validate_trimmed_profiles(root, dict(manifest, objects=[dict(row, virtual="old.o")]))
            recipe.write_bytes(b"#define XRT_MODULE_ALL\n")
            with self.assertRaises(ValueError):
                validate_trimmed_profiles(root, manifest)

    def test_relative_resource(self):
        root = Path.cwd()
        self.assertEqual(
            vfs.resolve_manifest_path("include/xl.h", root, root, root, root / "out"),
            root / "include" / "xl.h",
        )

    def test_relocated_resource(self):
        root = Path.cwd()
        output = root / "build" / "候选 runtime"
        for separator in ("/", "\\"):
            self.assertEqual(
                vfs.resolve_manifest_path(
                    "%XL6_VFS_OUTPUT_DIR%" + separator + "tcc_builtin_resources_runtime.c",
                    root, root, root, output,
                ),
                output / "tcc_builtin_resources_runtime.c",
            )

    def test_missing_sibling_never_uses_old_pack(self):
        # TemporaryDirectory 仅拥有本测试创建的目录，退出时由标准库清理。
        with tempfile.TemporaryDirectory(prefix="xl-vfs-path-") as directory:
            root = Path(directory).resolve()
            old = root / "build" / "tmp"
            old.mkdir(parents=True)
            (old / "tcc_builtin_resources_runtime.c").write_text("stale", encoding="utf-8")
            output = root / "candidate"
            manifest = root / "manifest.txt"
            manifest.write_text(
                "file|nested/runtime.c|%XL6_VFS_OUTPUT_DIR%/tcc_builtin_resources_runtime.c\n",
                encoding="utf-8",
            )
            with self.assertRaisesRegex(RuntimeError, "missing VFS resource source"):
                vfs.load_resources(manifest, root, root, root, output)
            output.mkdir()
            current = output / "tcc_builtin_resources_runtime.c"
            current.write_text("current", encoding="utf-8")
            resources = vfs.load_resources(manifest, root, root, root, output)
            self.assertEqual(len(resources), 1)
            self.assertEqual(resources[0].source, current)


if __name__ == "__main__":
    unittest.main()
