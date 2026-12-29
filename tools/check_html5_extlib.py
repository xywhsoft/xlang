"""Build the HTML5 package and cross-check DOM construction with html5lib."""
import argparse
import json
from pathlib import Path
import platform
import re
import shutil
import subprocess
import sys
import tarfile
import tempfile

from check_ml_extlibs import (ROOT, PLATFORM, WINDOWS, EXPECTED, archive_package, command, compiler_identity,
                              download, sha, tree, verify)


BINDING = ROOT / "lib/bindings/html5"
LIBRARY = "xlang_html5.dll" if WINDOWS else "libxlang_html5.so"
VERSION = "3.0.0"
DIGEST = "eafaa79ef9871f0bbb1978eda8677d184f7ecdcaa203d7cd25b3f86e32c014c2"
WHEELS = {
    "6c/dd/a834df6482147d48e225a49515aabc28974ad5a4ca3215c18a882565b028/html5lib-1.1-py2.py3-none-any.whl":
        "0d78f8fde1c230e99fe37986a60526d7049ed4bf8a9fadbad5f00e22e58e041d",
    "f4/24/2a3e3df732393fed8b3ebf2ec078f05546de641fe1b667ee316ec1dcf3b7/webencodings-0.5.1-py2.py3-none-any.whl":
        "a0af1213f3c2226497a97e2b3aa01a7e4bee4f403f95be16fc9acd2947514a78",
    "b7/ce/149a00dd41f10bc29e5921b496af8b574d8413afcd5e30dfa0ed46c2cc5e/six-1.17.0-py2.py3-none-any.whl":
        "4721f391ed90541fddacab5acf947aa0d3dc7d27b2e1e8eda2be8970586c3274",
}


def compile_lexbor(work, cc, jobs):
    src = Path(f"lexbor-{VERSION}")
    cmd = ["cmake", "-S", src, "-B", "build", "-DCMAKE_BUILD_TYPE=Release",
           "-DLEXBOR_BUILD_SHARED=OFF", "-DLEXBOR_BUILD_STATIC=ON",
           "-DCMAKE_POSITION_INDEPENDENT_CODE=ON", f"-DCMAKE_C_COMPILER={cc}"]
    if WINDOWS:
        cmd += ["-G", "MinGW Makefiles"]
    for step in [cmd, ["cmake", "--build", "build", "--parallel", str(jobs)]]:
        with (work / "compile.log").open("ab") as log:
            result = subprocess.run(step, cwd=work, stdout=log, stderr=subprocess.STDOUT, timeout=2400)
        if result.returncode:
            raise RuntimeError(f"Lexbor build failed. See {log.name}")
    return next((work / "build").rglob("liblexbor_static.a"))


def link_package(work, cc, archive):
    package = work / "extlibs/html5"
    lib = package / "native" / LIBRARY
    lib.parent.mkdir(parents=True)
    for part in ("src", "include", "examples", "test"):
        shutil.copytree(BINDING / part, package / part)
    shutil.copy2(BINDING / "README.md", package)
    for name in ("NOTICE", "LICENSE"):
        shutil.copy2(work / f"lexbor-{VERSION}" / name, package)
    link = [archive]
    if WINDOWS:
        exports = re.findall(r"\b(xl_html5_\w+)\(", (package / "include/xl_html5.h").read_text())
        (work / "binding.def").write_text("EXPORTS\n" + "\n".join(exports) + "\n", encoding="ascii")
        link.extend(["-static", "-Wl,--no-insert-timestamp", "binding.def"])
    else:
        (work / "binding.map").write_text("{ global: xl_html5_*; local: *; };\n", encoding="ascii")
        link.append("-Wl,--version-script=binding.map")
    command([cc, "-std=gnu11", "-O2", "-DNDEBUG", "-DLEXBOR_STATIC", "-DLEXBOR_WITHOUT_THREADS",
             "-Wall", "-Wextra", "-shared", "-s", "-I", package / "include",
             "-I", f"lexbor-{VERSION}/source", BINDING / "native/binding.c", *link, "-o", lib.relative_to(work)], work)
    spec = "native/" + LIBRARY
    manifest = {
        "name": "html5", "version": "2.2.0", "format": "xlang-package-1",
        "kind": "demo6-extlib", "abiVersion": "1",
        "artifact": {"kind": "source", "xlSources": ["src/legacy.xl", "src/dom.xl"], "includeDirs": ["include"]},
        "links": [spec], "loadlibs": [spec], "dependencies": [],
        "native": {"singleton": True, "loadName": lib.name, "version": VERSION,
                   "linkage": "dynamic", "platform": PLATFORM, "sha256": sha(lib)},
    }
    (package / "xlang.package.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    return archive_package(package, work)


def build(work, args):
    path = work.parent / "downloads" / f"lexbor-{VERSION}.tar.gz"
    url = f"https://codeload.github.com/lexbor/lexbor/tar.gz/refs/tags/v{VERSION}"
    download(path, url, DIGEST, args.fetch)
    with tarfile.open(path) as tar:
        tar.extractall(work, filter="data")
    archive = compile_lexbor(work, args.cc, args.jobs)
    return link_package(work, args.cc, archive)


def prepare_oracle(base, fetch):
    for suffix, digest in WHEELS.items():
        wheel = base / "downloads" / Path(suffix).name
        download(wheel, "https://files.pythonhosted.org/packages/" + suffix, digest, fetch)
        sys.path.insert(0, str(wheel))
    import html5lib
    return html5lib


def dom_rows(root, parent="", include_root=True):
    rows = []

    def walk(el, parent):
        if not isinstance(el.tag, str):
            return
        name = el.tag.rsplit("}", 1)[-1]
        text = "".join(dom_text(el))
        rows.append([name, parent, text, el.get("id", ""), el.get("data-id", "")])
        for child in el:
            walk(child, name)

    if include_root:
        walk(root, parent)
    else:
        for child in root:
            walk(child, parent)
    return rows


def compare_fragments(case, html5lib):
    inputs = [
        ("div", ""), ("div", "茶 &amp; 水 &#x1F600;<!--忽略-->尾"),
        ("section", "开始<b data-id='1'>粗体<i>内</b>斜体</i>结束"),
        ("p", "<b>粗</b><br>尾"), ("ul", "<li id='one'>A<li>乙<li>三"),
        ("dl", "<dt>店铺<dd>南站<dt>产品<dd>水"),
        ("table", "<tr id='r'><th>茶<th>价格<tr><td>绿茶<td>12"),
        ("table", "<col><col><tbody><tr><td>甲"),
        ("thead", "<tr><th>A<th>B"), ("tbody", "<td>甲<td data-id=two>乙"),
        ("tr", "<td>1<td>2<td>3"), ("td", "前<ul><li>一<li>二</ul>后"),
        ("colgroup", "<col id=a><col id=b>"),
        ("select", "<option>红<option selected>绿<optgroup label=A><option>蓝"),
        ("article", "<h2 id=t>开头</h2>\r\n<p>一<p>二 &lt; 三"),
        ("div", "<x-card data-id='中'>a<b>b</b>c</x-card>"),
        ("ol", "开头<li data-id='a' data-id='b'>1<li><em>2</em>"),
        ("div", "<svg><title>图</title><circle r='5'/></svg>"),
        ("section", "<!--1--><p>x<!--2-->y</p>z"),
        ("div", "<table><tbody><tr><td>A<td>B</table><p>结尾"),
    ]
    output = []
    for tag, source in inputs:
        root = html5lib.parseFragment(source, container=tag, namespaceHTMLElements=False)
        rows = dom_rows(root, tag, include_root=False)
        output.append([tag, source, "".join(dom_text(root)), rows])
    path = case / "expected.json"
    path.write_bytes(json.dumps(output, ensure_ascii=False).encode())
    return {"cases": len(output), "elements": sum(len(row[3]) for row in output),
            "contexts": sorted({tag for tag, _ in inputs}), "sha256": sha(path)}


def compare_dom(case, html5lib):
    documents = [
        "", "<title>A &amp; B</title><p>未关闭<p>第二段",
        "<!doctype html><div>before<br>after<img alt='花'></div>",
        "<ol><li>A<li><em>B</em><li>C</ol>",
        "<table><tr><td>one<td>two<tr><td>three</table>",
        "<table>foster <tr><td>x</td></tr>parent</table>",
        "<p><b><i>1</b>2</i>3", "<a><p></a></p>",
        "<div><p>one<address>two<p>three",
        "<select><option>红<option>绿<option>蓝</select>",
        "<div><!--ignore-->a&amp;b &#x1F600; &nbsp;</div>",
        "<textarea>\n&lt;b&gt; &amp;\r\ntext</textarea>",
        "<script>if (a < b) x = '&amp;';</script><style>span > p {}</style>",
        "<div data-id='1' data-id='2' class=x>dup</div>",
        "<h1 id='a'>A<h2 id='b'>B</h2>",
        "<section><p>一<p><strong>二</strong>三</section>",
        "<svg><title>矢量</title><circle r='3'/></svg>",
        "<form><fieldset><input disabled><button>go</button></fieldset></form>",
        "<dl><dt>Key<dd>Value<dt>Price<dd>42",
        "<div><span>左</span> + <span>右</span></div>",
    ]
    count = 0
    for i, html in enumerate(documents):
        root = html5lib.parse(html, namespaceHTMLElements=False)
        rows = dom_rows(root)
        count += len(rows)
        (case / f"{i}.html").write_bytes(html.encode())
        (case / f"{i}.json").write_bytes(json.dumps(rows, ensure_ascii=False).encode())
    return {"documents": len(documents), "elements": count}


def dom_text(element):
    if element.text:
        yield element.text
    for child in element:
        if isinstance(child.tag, str):
            yield from dom_text(child)
        if child.tail:
            yield child.tail


def check_edits(path, oracle):
    doc = oracle.parse(path.read_bytes(), namespaceHTMLElements=False, override_encoding="utf-8")
    if doc.findtext("head/title") != "茶 & 水 <清单>":
        raise ValueError("Wrong title after text replacement")
    result = {}
    for name, parity in (("source", 1), ("target", 0)):
        group = doc.find(f".//ul[@id='{name}']")
        expected = [i for i in range(257) if i % 5 and i % 2 == parity]
        if group is None or len(group) != len(expected):
            raise ValueError(f"Wrong list length for {name}")
        for row, i in zip(group, expected, strict=True):
            if (row.tag != "li" or row.get("data-n") != str(i) or row.text != f"第{i}项"
                    or len(row) != 1 or row[0].tag != "span" or row[0].text != "茶 & <水> 🙂"
                    or row[0].tail != "!" or len(row[0]) != 0):
                raise ValueError(f"Wrong edited DOM at {name}/{i}")
        result[name] = len(expected)
    if len(doc.findall(".//li")) != sum(result.values()):
        raise ValueError("Unexpected extra list items")
    return {**result, "sha256": sha(path)}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--work", type=Path, required=True)
    parser.add_argument("--cc", default="gcc")
    parser.add_argument("--jobs", type=int, default=3)
    parser.add_argument("--fetch", action="store_true")
    parser.add_argument("--verify-rebuild", action="store_true")
    args = parser.parse_args()
    base = args.work.resolve()
    if base.is_relative_to(ROOT) or sys.version_info < (3, 12):
        parser.error("Choose an external work directory and Python 3.12+")
    if platform.system() not in ("Windows", "Linux") or platform.machine().lower() not in ("amd64", "x86_64"):
        parser.error("Use Windows or Linux x64")
    base.mkdir(parents=True, exist_ok=True)
    work = Path(tempfile.mkdtemp(prefix=f"html5-{PLATFORM}-", dir=base))
    print(work, flush=True)
    compiler, sources = compiler_identity(), tree(BINDING)
    builders = {name: sha(ROOT / "tools" / name) for name in
                ("check_html5_extlib.py", "check_ml_extlibs.py", "check_core_extlibs.py")}
    if not 1 <= args.jobs <= 32:
        parser.error("Choose 1 to 32 compiler jobs")
    oracle = prepare_oracle(base, args.fetch)
    archive, package = build(work, args)
    counts = {}
    edits = []
    fragments = {}
    EXPECTED["html5"]["examples/catalog.xl"] = (
        '<table><caption>今日菜单</caption><thead><tr><th>商品</th><th>状态</th></tr></thead><tbody>'
        '<tr><td class="name">红茶</td><td>在售</td></tr><tr><td class="name">水 &amp; 果汁</td>'
        '<td>在售</td></tr></tbody></table>\n')
    EXPECTED["html5"]["examples/menu.xl"] = "<section><h2>饮品</h2><ul><li>茶 &amp; 水</li><li>牛奶</li></ul></section>\n"

    def prepare(case, source):
        if source.name == "edited.xl":
            edits.append(case)
            return lambda mode: [mode + ".html"]
        if source.name == "fragment_reference.xl":
            fragments.update(compare_fragments(case, oracle))
        if source.name == "comparison.xl":
            counts.update(compare_dom(case, oracle))
            return [str(counts["documents"])]
        return []

    tests = verify(package, package / "native" / LIBRARY, work, prepare=prepare)
    folder, = edits
    edited = {mode: check_edits(folder / (mode + ".html"), oracle) for mode in ("jit", "aot")}
    if edited["jit"] != edited["aot"]:
        raise ValueError("Different serialized edits in JIT and AOT")
    if counts != {"documents": 20, "elements": 123}:
        raise RuntimeError(f"Unexpected DOM reference size: {counts}")
    if (fragments.get("cases"), fragments.get("elements"), len(fragments.get("contexts", []))) != (20, 61, 14):
        raise RuntimeError(f"Unexpected fragment reference size: {fragments}")
    report = {
        "name": "html5", "platform": PLATFORM, "compiler": compiler, "sources": sources, "tests": tests,
        "installed": False, "archive": archive.as_posix(), "archiveSha256": sha(archive),
        "upstream": {"version": VERSION, "sha256": DIGEST},
        "cc": command([args.cc, "--version"], work).splitlines()[0],
        "cmake": command(["cmake", "--version"], work).splitlines()[0],
        "native": tree(package / "native"), "builders": builders,
        "reference": {**counts, "edits": edited, "fragments": fragments,
                      "wheels": {Path(k).name: v for k, v in WHEELS.items()}},
        "checks": ["check", "JIT", "AOT", "DOM order, parents, text and attributes against html5lib",
                   "HTML recovery, entity decoding, scoped CSS queries, traversal, mutation and round trip",
                   "257 created rows, remove and move across lists, detached references, cycles, text replacement",
                   "HTML fragments against html5lib in table, select, list and mixed content contexts",
                   "four adjacent positions, detached references, shallow and deep copies across documents",
                   "bad input, limits, ownership and closed handles, long escaped output"],
    }
    if args.verify_rebuild:
        other = Path(tempfile.mkdtemp(prefix=f"html5-{PLATFORM}-repeat-", dir=base))
        second, _ = build(other, args)
        if sha(archive) != sha(second):
            raise ValueError(f"Rebuild differs: {second}")
        report["rebuild"] = {"archive": second.as_posix(), "archiveSha256": sha(second)}
        report["checks"].append("byte-identical archives built in separate directories")
    if compiler_identity() != compiler or tree(BINDING) != sources:
        raise RuntimeError("Compiler or bindings changed during verification")
    if any(sha(ROOT / "tools" / name) != digest for name, digest in builders.items()):
        raise RuntimeError("Verification tools changed during verification")
    (work / "verification.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(f"Verified {len(tests)} cases in {package}")


if __name__ == "__main__":
    main()
