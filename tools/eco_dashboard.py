"""Render the offline ecosystem report from recorded evidence only."""
from html import escape

from eco_inventory import TARGETS


CASES = {
    "freetype": "拉丁与汉字字体回退、单色字形与像素所有权",
    "yaml": "中文配置、序列访问、缺失值与序列化往返",
    "network": "回环 HTTP、WebSocket 升级、双向帧与关闭", "wire": "网络和设备协议编码",
    "services": "缓存协议、消息与指标格式", "feed": "订阅、网页、日历与文档格式",
    "identity": "DNS 服务商、签名声明与登录地址", "mail": "邮件组装和 IMAP、POP3、SMTP 响应",
    "dispatch": "UTC 日程和 RPC 请求批次", "servers": "HTTP 路由参数与 WebSocket 服务配置",
    "transport": "报文长度、确认区间与二进制参数", "agents": "会话历史和只读工具资源声明",
    "app": "应用默认目录和服务", "host": "自定义宿主服务",
    "stdlib": "Unicode、序列化、时间、虚拟文件系统和异步文件",
    "portable": "SQLite、压缩、校验和结构化数据", "markup": "XML、INI、JSON 和二进制格式",
    "archive": "TAR 和六种压缩格式", "media": "图像读写与缩放、颜色、二维码、空字体拒绝",
    "http": "HTTP 正文、表单、Cookie 和流量控制", "utility": "版本、计量、文本和地理编码",
}
HEADER = """<!doctype html><html lang="zh-CN"><meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1"><title>xlang · 跨平台兼容性</title>
<style>
body{font:15px/1.6 system-ui,sans-serif;color:#192e3b;background:#f4f7fa;margin:0}
main{max-width:1280px;margin:auto;padding:32px 4%}h1{margin:4px 0 12px}h2{margin:32px 0 10px}
section{border:1px solid #d7e2e8;background:white;overflow:auto;max-height:65vh;border-radius:10px}
table{border-collapse:collapse;width:100%;font-variant-numeric:tabular-nums}
th,td{padding:9px 14px;text-align:left;border-bottom:1px solid #e2e9ee}th{white-space:nowrap}
thead th{background:#e6eef4;position:sticky;top:0}tbody tr:hover{background:#f5fafe}
small{display:block;font-size:13px;color:#536978}code{color:#185477}p{color:#405867}
b{color:#577081;font-size:14px}.L5{color:#00654e}.L3{color:#1659a0}.failed,.timeout{color:#a52724}
nav{display:flex;gap:10px;align-items:center;flex-wrap:wrap;margin:12px 0}
input,select{font:inherit;padding:6px 10px;min-width:10em;background:white;border:1px solid #b6cad4;border-radius:6px}
input{width:min(410px,85%)}output{color:#536978}td:last-child{overflow-wrap:anywhere}
</style><main><code>XLANG / SDK</code><h1>跨平台兼容性</h1>"""

FILTER = """<script>
for(const nav of document.querySelectorAll('nav')){
 const rows=Array.from(nav.nextElementSibling.querySelectorAll('tbody tr'));
 const apply=()=>{
  const term=nav.querySelector('input').value.trim().toLowerCase();
  const [target,state,group]=Array.from(nav.querySelectorAll('select'),s=>s.value);
  let shown=0;
  for(const row of rows){
   const cells=Array.from(row.querySelectorAll('[data-state]'));
   const match=(!target && !state) || cells.some(c=>(!target || c.dataset.platform===target) &&
    (state ? c.dataset.state===state : c.dataset.state==='L1'));
   row.hidden=!match || !row.textContent.toLowerCase().includes(term) ||
    (!!group && !row.dataset.groups.split(' ').includes(group));
   if(!row.hidden)shown++;
  }
  nav.querySelector('output').textContent=shown+' / '+rows.length;
 };
 nav.addEventListener('input',apply);apply();
}
</script></main></html>"""


def select(title, options):
    return (f'<select aria-label="{title}"><option value="">{title}</option>' +
            "".join(f'<option value="{escape(k)}">{escape(v)}</option>' for k, v in options) + "</select>")


def table(columns):
    return ("<section><table><thead><tr>" + "".join(f"<th>{escape(c)}</th>" for c in columns)
            + "</tr></thead><tbody>")


def dashboard(report, inventory, dest):
    groups = report.get("groups", {})
    rows = report["matrix"]
    labels = {"native": "默认 TCC", "commonTcc": "公共组 TCC", "win_x64": "Windows x64", "linux_x64": "Linux x64",
              "android_arm64": "Android ARM64"}
    end = "</tbody></table></section>"
    lines = [HEADER, f'<small>{escape(report["date"])} · {escape(report["host"])}</small>',
             "<p>L1 导入检查　L2 编译　L3 链接　L4 运行　L5 指定行为通过。链接通过仍需在目标环境验证行为。</p>",
             "<h2>测试组</h2>", table(["范围"] + [labels[r["target"]] + " · " + r["backend"] for r in rows])]
    for case in dict.fromkeys(c for row in rows for c in row["tests"]):
        lines.append(f'<tr><td><code>{escape(case)}</code><small>{escape(CASES.get(case, ""))}</small></td>')
        for row in rows:
            item = row["tests"].get(case, {})
            level = escape(item.get("level", "—"))
            detail = item.get("environment") or item.get("triple", "")
            lines.append(f'<td><b class="{level}">{level}</b><small>{escape(detail)}</small></td>')
        lines.append("</tr>")
    lines.append(end)
    status = "通过" if report.get("hostZipGlobals") == "passed" else "本轮未纳入"
    lines.append(f"<p>行为结果限于各组的断言。宿主 ZIP 全局对象退出检查为{status}。</p>")
    if inventory:
        packages = inventory["packages"]
        lines += ["<h2>扩展包导入</h2>",
                  "<p>默认 TCC 使用宿主目录，公共组 TCC 显式指定锁定包目录。原生组 TCC 显式选择 Windows 目标目录。未安装为 missing，无实现为 unsupported，"
                  "导入失败为 failed。单选平台时显示导入通过的包。悬停查看诊断。</p>",
                  '<nav><input aria-label="包名或依赖" placeholder="查找包名、版本或依赖">',
                  select("导入平台", labels.items()),
                  select("导入结果", [(s, s) for s in ("L1", "missing", "unsupported", "failed", "timeout", "untested")]),
                  select("测试组", [(c, c) for c in groups]),
                  '<output></output></nav>', table(["包 / 版本", *labels.values(), "测试组", "依赖"])]
        for name, package in packages.items():
            cases = [c for c, names in groups.items() if name in names]
            lines.append(f'<tr data-groups="{escape(" ".join(cases))}"><td><code>{escape(name)}</code>'
                         f'<small>{escape(package["version"])}</small></td>')
            for t in labels:
                evidence = package["evidence"].get(t, {"state": "untested"})
                state = escape(evidence["state"])
                variant = package.get("targetVariants", {}).get(t)
                desc = escape(evidence.get("diagnostic", ""))
                version = f'<small>{escape(variant["version"])} · 目标包</small>' if variant else ""
                lines.append(f'<td data-platform="{t}" data-state="{state}" title="{desc}">'
                             f'<b class="{state}">{state}</b>{version}</td>')
            deps = package.get("dependencyError") or ", ".join(package.get("commonClosure", package.get("closure", [])))
            lines.append(f'<td>{escape(", ".join(cases))}</td><td>{escape(deps)}</td></tr>')
        lines += [end, "<h2>标准库登记</h2><p>含重载和生成片段。登记数量不能用于推算测试覆盖率。</p>",
                  '<nav><input aria-label="标准库签名或能力" placeholder="查找签名、能力或原生符号"><output></output></nav>',
                  table(["种类", "签名", "能力", "原生符号"])]
        for p in inventory["stdlib"]:
            fields = (p["kind"], p["signature"], p["capability"], ", ".join(p["symbols"]))
            lines.append("<tr>" + "".join(f"<td>{escape(s)}</td>" for s in fields) + "</tr>")
        lines.append(end)
    dest.write_text("\n".join([*lines, FILTER]), encoding="utf8")
