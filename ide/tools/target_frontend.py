"""Project target checks from the compiler into the reviewed LSP frontend.

The pinned parser and optimizer have their own source contracts. Copy only
the target-specific portions of the compiler into private build inputs.
"""
from pathlib import Path
import hashlib


def targets(engine, frontend, output, sources, inputs):
    dest = output / "pp"
    def capture(path):
        raw = path.read_bytes()
        inputs[str(path)] = hashlib.sha256(raw).hexdigest()
        return raw.decode("utf-8-sig").replace("\r\n", "\n")

    def section(text, first, end):
        if text.count(first) != 1:
            raise ValueError("compiler target declaration changed at " + first)
        start = text.index(first)
        return text[start:text.index(end, start)]

    def save(relative, body):
        path = dest / relative
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(body, encoding="utf8", newline="\n")
        inputs[str(path)] = hashlib.sha256(path.read_bytes()).hexdigest()
        return path

    for path in ("src/backend/xl6_target.h", "src/backend/xl6_target_abi.h"):
        save(path, capture(engine / path))
    header = "src/package/xl6_package.h"
    old = capture(frontend / header)
    fields = section(capture(engine / header), "    int target; /* Optional platform", "    char* staticManifest;")
    save(header, old.replace("    char* staticManifest;", fields + "    char* staticManifest;"))
    package = capture(engine / "src/package/xl6_package.c")
    imports = capture(engine / "src/compile/xl6_imports.c")
    stdlib = capture(engine / "src/stdlib/xl6_stdlib.c")
    missing = '        snprintf(message,\n                 sizeof(message),\n                 "cannot resolve import'
    edits = {
        "xl6_package.c": [
            ('    if (xl6PackageValueHasField(native, "linkage"))',
             section(package, '    if (xl6PackageValueHasField(native, "platform"))', '    if (xl6PackageValueHasField(native, "linkage"))')),
            ("    xrtFree(manifest->nativeInfo.version);", "    xrtFree(manifest->nativeInfo.profile);\n"),
            ("    if ( xl6PackageTryEnvPackagePath(result, target) )",
             section(package, "    const XL6_PpOptions *opts=xl6PpCurrent();", "    if ( xl6PackageTryEnvPackagePath(result, target) )")),
        ],
        "xl6_imports.c": [
            ("    if (manifest->nativeInfo.linkage || manifest->links.count)",
             section(imports, "    if (manifest->nativeInfo.target &&", "    if (manifest->nativeInfo.linkage || manifest->links.count)")),
            ("    if ( xl6ImportsTryBuiltinFeatureImport(target, deps) )",
             section(imports, "    if (xl6TargetClang() &&", "    if ( xl6ImportsTryBuiltinFeatureImport(target, deps) )")),
        ],
        "xl6_stdlib.c": [
            ("    if ( node->kind == XL6_AST_MODULE || node->kind == XL6_AST_BLOCK ) {",
             section(stdlib, "    if ((node->kind==XL6_AST_TYPE || node->kind==XL6_AST_NAME)", "    const XL6_StdlibFunc* count")),
            ("                xl6StdlibMarkFuncUsed(used, ns, node->text);",
             section(stdlib, "                const char* requirement=NULL;", "                xl6StdlibMarkFuncUsed(used, ns, node->text);")),
        ],
    }
    mapped = []
    for path, owned in sources:
        if path.name in edits:
            body = capture(path)
            for anchor, addition in edits[path.name]:
                if body.count(anchor) != 1:
                    raise ValueError("pinned target anchor changed in " + path.name + " at " + anchor)
                body = body.replace(anchor, addition + anchor)
            if path.name == "xl6_imports.c":
                end = "        xl6DiagAddFile(diags, xl6AstSourcePath(importNode),"
                body = body.replace(section(body, missing, end),
                                    section(imports, "        const XL6_PpOptions *pp=xl6PpCurrent();", end))
            path = save(path.name, '#include "src/backend/xl6_target_abi.h"\n' + body)
        mapped.append((path, owned))
    inputs[str(Path(__file__))] = hashlib.sha256(Path(__file__).read_bytes()).hexdigest()
    return mapped
