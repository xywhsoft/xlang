"""Adapt the first-party binding READMEs to the files present in a complete SDK kit."""

from pathlib import PureWindowsPath
import posixpath
import re
from urllib.parse import unquote

from check_xrt_package_inputs import BINDINGS, member
from check_xrt_sample_runs import CASES
from eco_packages import digest


# These READMEs use inline file links. Leave fenced examples and inline code alone.
LINK = re.compile(r"`+[^`\n]*`+|\[([^\]\n]+)\]\(([^()\n]+)\)")
FENCE = re.compile(r"^ {0,3}(`{3,}|~{3,})")
RUN = re.compile(r"\bxl(?:\.exe)? run (extlibs/[\w./-]+\.xl)\b")

HOSTED = re.compile(r"^```powershell\n((?:\./xl\.exe run extlibs/xmqtt/examples/[\w-]+\.xl"
                    r" --native-linkage dynamic[^\n]*\n)+)```$", re.M)


def source_mqtt(match):
    for key in RUN.findall(match[1]):
        member(BINDINGS / "xmqtt/hosted", key.removeprefix("extlibs/xmqtt/"))
    return "> 此范例需使用包含 MQTT 客户端和服务端的原生包。"


def check_path(root, parent, path):
    """Check spelling on Windows too, before the kit is moved to a case-sensitive FS."""
    key = posixpath.normpath(posixpath.join(parent, path))
    if (PureWindowsPath(path).anchor or "\\" in path or ":" in path
            or key == ".." or key.startswith("../")):
        raise ValueError(f"external SDK path {parent}/{path}")
    here = root
    for part in key.split("/"):
        if not here.is_dir() or not any(p.name == part for p in here.iterdir()):
            raise ValueError(f"missing SDK path {parent}/{path}")
        here = here / part
    if not here.resolve().is_relative_to(root.resolve()):
        raise ValueError(f"external SDK path {parent}/{path}")
    return here


def render(runtime, name, native, *, source=None):
    package = f"extlibs/{name}"
    staged = source is None
    if staged:
        source = runtime / package / "README.md"
    title, _, body = source.read_text(encoding="utf-8-sig").partition("\n")
    if not title.startswith("# "):
        raise ValueError(f"missing package title in {source}")
    guide = f"../../examples/packages/{name}.md"
    first = f"examples/{CASES[name][0]}.xl"
    check_path(runtime, package, guide)
    check_path(runtime, package, first)
    if name == "xmqtt" and not native:
        body = HOSTED.sub(source_mqtt, body)
    lines = [
        title, "",
        f"从 [第一个范例]({first}) 开始，在 SDK 根目录运行以下命令。"
        f"可在[本包指南]({guide})里核对输出、继续练习或查看完整范例目录。", "",
        "```sh", f"./xl run {package}/{first}", "```", "",
        "下文涉及 `lib/bindings`、`tools` 和开发验收材料的路径以 xlang 源码仓库为根目录。"
        "使用安装包时无需设置 `XLANG_PACKAGE_PATH`。", "",
    ]
    # An incremental kit can contain a mix of raw and already installed
    # READMEs. Validate a generated guide against its unmodified source
    # before keeping it. Reprocessing it would duplicate the introduction.
    if staged and body.startswith("\n".join(lines[1:])):
        original = BINDINGS / name / "README.md"
        expected = render(runtime, name, native, source=original)
        if source.read_bytes() != expected.encode("utf8"):
            raise ValueError(f"stale {name} lessons")
        return expected
    refs = {}

    def link(match):
        label, url = match.groups()
        if not url or url.startswith(("#", "https://", "http://", "mailto:")):
            return match[0]
        path = unquote(url.partition("#")[0])
        if path.startswith("../../../examples/learn/"):
            # The installed chapter is generated from the selected lessons only.
            target = path.removeprefix("../")
            check_path(runtime, package, target)
            return f"[{label}]({target})"
        hosted = name == "xmqtt" and path.startswith("hosted/examples/")
        if hosted and native:
            # Native MQTT installs the hosted examples beside the other lessons.
            target = path.removeprefix("hosted/")
            check_path(runtime, package, target)
            return f"[{label}]({url.removeprefix('hosted/')})"
        if hosted:
            member(BINDINGS / name, path)
        dev = (path.startswith(("../../../dev/", "../../../docs/", "../../../tools/",
                                "../../../examples/network/"))
               or re.fullmatch(r"(?:\.\./x[\w-]+/)?(?:test|bench)/.+", path)
               or hosted)
        if dev:
            key = posixpath.normpath(posixpath.join("lib/bindings", name, path))
            if key.startswith("../") or "\\" in key or ":" in key:
                raise ValueError(f"invalid source reference {url}")
            number = refs.setdefault(key, len(refs) + 1)
            return f"{label}〔{number}〕"
        check_path(runtime, package, path)
        return match[0]

    fence = ""
    for line in body.lstrip("\n").splitlines():
        marker = FENCE.match(line)
        if marker:
            if not fence:
                fence = marker[1]
            elif marker[1].startswith(fence) and not line[marker.end():].strip():
                fence = ""
        elif not fence:
            line = LINK.sub(link, line)
        for key in RUN.findall(line):
            check_path(runtime, "", key)
        lines.append(line)
    if fence:
        raise ValueError(f"unterminated example block in {source}")
    if refs:
        lines.extend(["", "## 源码仓库中的参考文件", "",
                      "以下路径供查阅实现、测试或构建记录时使用。运行范例无需这些文件。", ""])
        lines.extend(f"{number}. `{key}`" for key, number in refs.items())
    return "\n".join(lines).rstrip() + "\n"


def check_readme(package, original, native):
    """Accept only the staged README or the exact guide generated from its source."""
    source = original / "README.md"
    installed = (package / "README.md").read_bytes()
    if installed == source.read_bytes():
        return
    if package.name == original.name and package.parent.name == "extlibs":
        expected = render(package.parent.parent, package.name, native, source=source)
        if installed == expected.encode("utf8"):
            return
    raise ValueError(f"stale {original.name} lessons")


def install_readmes(runtime, products):
    for name, product in products.items():
        package = runtime / "extlibs" / name
        if digest(package) != product["sha256"]:
            raise ValueError(f"package changed before installing README for {name}")
        text = render(runtime, name, bool(product.get("native")))
        (package / "README.md").write_text(text, encoding="utf8", newline="\n")
        product["sha256"] = digest(package)
