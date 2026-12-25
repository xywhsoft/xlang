"""Generate offline reading and running guides for an assembled XRT source kit."""

from collections import defaultdict
import json
import re

from check_xrt_sample_runs import CASES
from xrt_example_practice import exercises


# Describe the exact first program whose output the sample runner verifies.
FIRST = {
    "xacme": "枚举当前运行库内置的 DNS 服务商。第一行是数量，随后每行显示一个服务商标识。",
    "xcron": "用唤醒句柄通知调度线程。观察等待结束时已有多少项任务到期。",
    "xhttp": "把范围请求应用到十字节的资源，生成部分响应的 Content-Range 字段。",
    "xhttp-client": "向同一进程里的 HTTP 服务端发送 GET 请求，打印状态码和正文。",
    "xhttp-policy": "从已有缓存片段算出还需请求的字节范围。每行给出一对起止位置。",
    "xhttp-server": "用路由表达式提取用户名和路径，观察编码后的斜线在路径中的表示。",
    "ximap": "逐个读取服务器能力列表中的名称。游标记录下次解析的起点。",
    "xjwt": "用示例数据同时检查签名、有效期、签发者和受众，读取通过检查的受众名称。",
    "xllm": "读取模型客户端的默认超时和输出上限，修改后再读一次。此例无需启动模型。",
    "xllm-session": "在系统消息后借用会话历史。读完请求后先关闭请求，再关闭会话。",
    "xmail": "将邮件构建器输出的片段写入缓冲区，检查已写入的字节数。",
    "xmqtt": "分两次提供 MQTT 固定头，观察输入不足和可以计算完整帧长时的不同结果。",
    "xoauth2": "在本地选择提供方并构造授权地址。无需登录或联网。",
    "xpop3": "解析邮箱统计回复，读出消息总数和字节数。",
    "xredis": "向本机模拟服务端发送 PING 并检查 PONG。无需安装 Redis。",
    "xrpc": "解码批量消息，根据是否有请求标识区分调用与通知。",
    "xrudp": "把收到的包号记入历史，观察相邻确认区间如何合并。",
    "xsmtp": "读取多行回复中的一行。输出依次是状态码、文本偏移量和文本长度。",
    "xssh": "计算三字节负载的填充量、包长字段和线路总长度。",
    "xtp": "按发送次序读取数组参数，检查含零字节的值。",
    "xwork": "在执行前查看批次计划中的路径与访问方式。此例只读取计划，不调用模型。",
    "xws": "创建连接配置，查看客户端角色、消息与帧的大小限制和关闭超时。",
    "xws-client": "在回环地址上完成 WebSocket 升级，核对选中的子协议，打印状态码和收到的文本。",
    "xws-group": "获取空组快照，封闭成员列表并等待一次异步广播结束。",
    "xws-server": "配置服务端压缩要求，检查配置与子协议是否有效。",
}

# Top-level statements can run without a main function. Some examples export
# helpers AND have their own entry point, so never classify by imports alone.
SUPPORT = {
    "xhttp-client/examples/fixtures/http_peer.xl",
    "xhttp-server/examples/read_file_body.xl", "xhttp-server/examples/tls_lesson_identity.xl",
    "xredis/examples/fixtures/tls_lesson_identity.xl", "xrudp/examples/fixtures/loopback.xl",
    "xrudp/examples/fixtures/session_pair.xl", "xws-client/examples/loopback_peer.xl",
    "xws/examples/loopback_exchange.xl",
    "xws-group/examples/loopback_members.xl", "xws-server/examples/loopback_wire.xl",
}
MQTT_SUPPORT = {"xmqtt/examples/tls_lesson_identity.xl", "xmqtt/examples/ws_loopback_peer.xl"}
MQTT_FORWARD = "xmqtt/examples/forward_a_local_mqtt_message.xl"
IMPORT = re.compile(r'^[ \t]*(?:from|import)[ \t]+"([^"]+\.xl)"', re.M)


def source_link(key):
    title = key.split("/examples/", 1)[1]
    return f"[`{title}`](../../extlibs/{key})"


def local_imports(path, root):
    """Resolve direct imports within this installation's example directories."""
    for filename in IMPORT.findall(path.read_text(encoding="utf-8-sig")):
        target = (path.parent / filename).resolve()
        parts = target.relative_to(root).parts
        if len(parts) < 3 or parts[1] != "examples" or not target.is_file():
            raise ValueError(f"{path.name} imports missing example source {filename}")
        yield target


def examples_by_package(root, products):
    """Check all local source references, including helpers in other packages."""
    files = {}
    for name, report in products.items():
        paths = sorted((root / name / "examples").rglob("*.xl"))
        if len(paths) != report["examples"]:
            raise ValueError(f"example count changed for {name}")
        files.update((p.relative_to(root).as_posix(), p) for p in paths)
    includes = defaultdict(list)
    for key, path in files.items():
        for source in local_imports(path, root):
            target = source.relative_to(root).as_posix()
            if target not in files:
                raise ValueError(f"{key} imports missing example source {target}")
            if target not in includes[key]:
                includes[key].append(target)
    return files, includes


def walk_sources(entry, imports):
    """List the entry first, then its local imports in breadth-first order."""
    sources = [entry]
    seen = {entry}
    for key in sources:
        for target in imports(key):
            if target not in seen:
                seen.add(target)
                sources.append(target)
    return sources


def example_sources(entry, includes):
    return walk_sources(entry, lambda key: includes.get(key, ()))


def example_layout(root, products):
    """Count entry points and support sources using the reviewed guide roles.

    A program may export helpers or run at top level, so imports and the
    presence of a main function alone cannot determine its role.
    """
    files, includes = examples_by_package(root.resolve(), products)
    helpers = SUPPORT
    if products.get("xmqtt", {}).get("native"):
        helpers = helpers | MQTT_SUPPORT
        if MQTT_FORWARD not in files:
            raise ValueError("missing MQTT forwarding example")

    # A helper must be reachable from a real program. An isolated cycle of
    # helpers can pass a simple check that each file has an incoming import.
    pending = list(files.keys() - helpers)
    reached = set(pending)
    while pending:
        for key in includes.get(pending.pop(), ()):
            if key not in reached:
                reached.add(key)
                pending.append(key)
    if missing := helpers - reached:
        raise ValueError(f"unreachable XRT example support files: {sorted(missing)}")

    counts = {name: {"programs": 0, "support": 0} for name in products}
    for key in files:
        name = key.split("/", 1)[0]
        counts[name]["support" if key in helpers else "programs"] += 1
    return files, includes, helpers, counts


def write_guides(examples, products):
    if products.keys() != FIRST.keys() or products.keys() != CASES.keys():
        raise ValueError("expected a first program for every XRT package")
    root = (examples.parent / "extlibs").resolve()
    files, includes, helpers, counts = example_layout(root, products)
    native = products.get("xmqtt", {}).get("native")
    catalog = json.loads((examples / "learn/catalog.json").read_bytes())["lessons"]
    guides = examples / "packages"
    guides.mkdir()
    for name in sorted(products):
        stem, expected = CASES[name]
        first = f"{name}/examples/{stem}.xl"
        if first not in files or first in helpers:
            raise ValueError(f"missing first program for {name}")
        lines = [f"# {name}", "", "[全部扩展范例](../README.md)", "", "## 先运行一个范例", "",
                 FIRST[name], "", f"打开 {source_link(first)}，在配套 SDK 根目录运行。", "",
                 "```sh", f"./xl run extlibs/{first}", "```", "",
                 "预期输出", "", "```text", expected, "```", ""]
        manifest = json.loads((root / name / "xlang.package.json").read_bytes())
        peers = [entry["name"] for entry in manifest["dependencies"]]
        if not set(peers) <= products.keys():
            raise ValueError(f"missing guide for a dependency of {name}")
        if peers:
            links = [f"[{peer}]({peer}.md)" for peer in peers]
            lines.extend(["本包直接依赖 " + "、".join(links) + "。", ""])
        if name == "xmqtt" and native:
            lines.extend(["## 本机消息转发", "",
                          f"此目录包含 `{native['platform']}` 的动态库和静态归档。"
                          "在同一进程中创建代理、订阅端和发布端，无需连接外部服务器。", "",
                          "```sh", f"./xl run extlibs/{MQTT_FORWARD}", "```", "",
                          "预期输出 `forwarded sensors/room 21`。", ""])
        elif name == "xmqtt":
            lines.extend(["此处使用报文、会话与日志源码包。TCP 客户端和服务端范例随原生包提供。", ""])
        followups = exercises(name, stem)
        if followups:
            lines.extend(["## 再试两个范例", "",
                          "在配套 SDK 根目录运行。两个程序都可以独立启动，只使用示例数据或本机回环。", ""])
        for number, (extra, description, output) in enumerate(followups, 1):
            key = f"{name}/examples/{extra}.xl"
            if key not in files or key in helpers:
                raise ValueError(f"missing practice program for {name}: {extra}")
            lines.extend([f"### {number}. {source_link(key)}", "", description, "",
                          "```sh", f"./xl run extlibs/{key}", "```", "",
                          "预期输出", "", "```text", output, "```", ""])
        lessons = [row for row in catalog if row["extension"]["name"] == name]
        if lessons:
            lines.extend(["## 分步练习", ""])
            for row in lessons:
                lines.append(f"- [{row['title']}](../learn/{row['path']})")
            lines.append("")
        lines.extend(["## 范例源码", "",
                      f"本包有 {counts[name]['programs']} 个范例入口和 {counts[name]['support']} 个配套源码文件。"
                      "部分范例需要外部服务、文件或环境变量。请先阅读源码中的运行条件。", ""])
        sources = [key for key in files if key.startswith(name + "/")]
        for key in sources:
            if key in helpers:
                continue
            line = "- " + source_link(key)
            companions = example_sources(key, includes)[1:]
            if companions:
                line += " · 配套源码 " + "、".join(map(source_link, companions))
            lines.append(line)
        support = [key for key in sources if key in helpers]
        if support:
            lines.extend(["", "## 供其他范例导入的文件", ""])
            lines.extend("- " + source_link(key) for key in support)
        (guides / f"{name}.md").write_text("\n".join(lines) + "\n", encoding="utf8", newline="\n")
    return counts
