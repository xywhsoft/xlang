# XWORK 4.0 本地预览

[六包还原脚本](prepare.py) 将 XWORK、XLLM、XLLM-Session 和三项 HTTP 依赖还原到新目录。需要完整套件时，请看[一起还原 25 个包](#一起还原-25-个包)。主线已安装的包不会变动。需要本地 xlang、XRT 仓库和可用的 Git、Python、xl。

在 xlang 仓库根目录执行下列 PowerShell 命令。$root 和验收输出应指向尚不存在的目录。请把 $xl 换成与预览匹配、没有预装同名包的开发工具链。

```powershell
$preview = "dev/extlibs/xrt-integration/xwork4-20261226"
$root = "D:/xlang-preview/work4"
$xl = "D:/xlang-preview/plain/win_x64/xl.exe"
python -B "$preview/prepare.py" --xrt D:/git/xrt --out $root
python -B "$preview/check.py" --root $root --xl $xl --out "$root-check" --case executor_tools --case finish_once --case resume_preflight --case resume_group --case finish_interrupted --case toolcb_image --case exchange_thread
```

[prepare.py](prepare.py) 先还原[模型与会话预览](../xllm4-20261226)，再应用 [XWORK 变更](package.patch)。脚本从本地 Git 提交读取上游实现，并核对六个包的实现头、声明头和补丁摘要。Windows 和 Linux 使用各自平台的 xl。若已在隔离 SDK 中按相同版本构建并安装六个包，给 check.py 加上 `--native` 并使用该 SDK 的 xl 即可检验静态和动态链接。省略 `--case` 可运行已登记的 91 个范例、94 个顶层测试和两个原生对照。收录范围与已通过范围分别见脚本和验收记录。

还原目录也包含原生包构建工具依赖的 `tools/xrt_hosted` 模板和 Windows 栈探测源码 `win_stack_probe.S`。请使用同一还原目录依次构建 XHTTP、XHTTP-Policy、XHTTP-Client、XLLM、XLLM-Session 和 XWORK。依赖头文件按原始字节核对，旧 SDK 中仅换行不同的文件也会导致校验失败。

MCP 的进程管道和 HTTP 回环测试会启动配套的本地服务，并逐项检查协议记录。

```powershell
python -B "$root/tools/check_xwork_mcp.py" --source --xl $xl --out "$root-stdio"
python -B "$root/tools/check_xwork_mcp.py" --source --http --xl $xl --out "$root-http"
```

## 从中断恢复

打开还原目录中的 `lib/bindings/xwork/README.md`。建议先运行 `run_offline.xl`，再运行 `resume_decision.xl` 和 `resume_group.xl`。后两个范例先检查待处理的工具调用。用 `row.identify(decision)` 复制该次执行的身份，再把决定和对应的工具调用 ID 加入批次。`snapshot.validate` 负责检查这份快照里的决定。实际恢复还会检查当前会话，避免使用已经过期的决定。

如果明确要结束这一轮，参看 `finish_interrupted.xl`。传入最后亲自检查过的记录序号。完成时会话会写入结果不确定的工具记录以及合成回复。失败时重新检查末尾状态，部分记录可能已经写入。

## 直接执行工具

`executor_session.xl` 展示如何把工具定义复制给一个空请求，在本机临时目录执行读取，再取出结果。执行器交付了结果时 `execute` 返回真。工具操作是否成功由 `success` 给出。`executor_tools.xl` 还会验证文件不存在时保留诊断，后续读取能够正常完成。

## 重新发现工具与复用技能

[工具选择和结果写入](selection.patch) 增加了三个独立范例。先运行 `mcp_selection.xl` 了解如何保存工具身份，再查看 `test/mcp/stdio.xl` 如何重新发现并核对工具。恢复一项选择不会执行工具。工具的身份或授权发生变化时，请重新检查用户选择。

`tool_preview.xl` 为超长结果提供摘要。`skill_reuse.xl` 演示如何给技能正文做标记。同一会话中，参数与正文均相同时可以复用已提交的内容。工具回调每次仍会运行。

## 解析和调用技能

[技能文档和目录](skills.patch) 提供四个独立练习。依次运行 `skill_document.xl`、`skill_expand.xl`、`skill_catalog.xl` 和 `skill_resource.xl`。前两项只解析文档或做文字替换，后两项检查来源、摘要和权限。资源范例使用内存里的三个字节，实际读取文件时必须由宿主核验版本和文件所在目录。

```powershell
python -B "$preview/check.py" --root $root --xl $xl --out "$root-skills" --case skill_document --case skill_expand --case skill_catalog --case skill_resource --case skill_fields --case skill_search --case skill_read --case skill_page --case skill_reentry
python -B "$root/tools/test_check_xwork.py"
```

## 复用技能查询结果页

[结果页和参数名复用](reuse.patch) 增加 `skill_page.xl` 和 `skill_reentry.xl`。需要连续翻页时，在循环外调用一次 `catalog.search`，再把上次的游标和同一页传给 `catalog.searchInto`。检查调用成功后，还要检查条目数。写入时的授权回调看不到正在填充的条目，无法向当前页递归写入。

若文档已解析，可用 `doc.expandTemplate` 按文档中的参数名展开自备模板。此函数不执行权限检查。通过目录取得技能正文时仍须使用 `invoke`。

## 性能对照

[性能程序](bench.patch) 需使用与此预览配套的原生包。把 `$native` 指向同版本 Windows 或 Linux 工具链中的 xl。脚本交替运行手写 C 与 xlang，保留产物摘要、冷启动和重复测量数据。每次请使用新的输出目录。

```powershell
python -B "$root/tools/check_xwork_bench.py" --xl $native --out "$root-skill-static" --workload skill --linkage static --pairs 3 --warm 32
python -B "$root/tools/check_xwork_bench.py" --xl $native --out "$root-skill-dynamic" --workload skill --linkage dynamic --pairs 3 --warm 32
python -B "$root/tools/check_xwork_allocations.py" --xl $xl --out "$root-allocations"
```

## 边界

本预览已核对 XWORK 4.0 的全部 217 个公共函数和 172 个常量。该数字统计语言入口。运行阶段、模型路由和事件回调的测试见 [contracts.patch](contracts.patch)。已迁移本地模型和通知基准，并增加技能对照。正式包切换需继续验证跨平台执行、生命周期和桥接开销。

## 模型操作的断线重连

[重连补丁](reconnect.patch) 把联合预览的 XRT 版本固定在 `e4fc359f`。在已还原的六包目录下运行下面的检查。原生包需重新构建 XWORK，旧包中的模型调用不识别新的重连方式。

```powershell
python -B "$preview/check.py" --root $root --xl $xl --out "$root-reconnect" --case reconnect_model --case model_reconnect --case reconnect_nested
```

先看 `examples/reconnect_model.xl`。模拟网关第一次返回 503。约一秒后再次取得路由，只有沿用操作键、调用方身份和正文才能拿到结果。输出依次为 `重连` 和 `收到 2 0`。传输层每次只尝试一次，生成重试上限为零。第二次模型调用仍属于第一次操作。

只有在网关按幂等键处理重复提交并核对正文时才调用 `route.enableReconnect(key, identity)`。每个不同的操作单独分配键。每次获取路由都要重新提供这两个值。若调用返回 `false`，应停止本次路由。重连时可通过 `attempt.kind == work.XWORK_MODEL_RECONNECT` 识别先前的操作，在允许再次发送前检查原操作的回执。身份用于区分调用方，不要传入密钥。

- 键包含 1 至 96 个可见 ASCII 字符，不含空格。身份占 1 至 64 个 UTF-8 字节，不含 ASCII 控制字符，首尾不能有空格。
- 同一路由只能成功设置一次。XWORK 在再次发送前比较键和身份，限制等待时间、重发次数和已交付输出的处理。等待开始时 `diagnosticRetryAfterMs` 为正，正常结束时为零。等待被取消时不会再发起本次调用。
- `test/model_reconnect.xl` 还检查更换键、更换身份、省略键、403、拒绝路由、异常和过期视图。测试只使用进程内的模拟网关。
- `test/reconnect_nested.xl` 让两个智能体共用一组回调。普通请求复用创建回调组时预留的存储，嵌套请求另行申请。测试在内层注入一次分配失败并重试，核对外层仍使用原键，下一次取路由时仍可复用原存储。

## 一起还原 25 个包

[prepare_all.py](prepare_all.py) 可单独运行。它先还原六包预览，再从固定的 xlang 提交 `62cbb3815` 补齐其余 19 个包和分步练习。在新目录内生成配套的 `portable.lock.json` 和 `dev/extlibs/xrt-integration/preview-inputs.json`，核对上游文件、依赖版本、ABI 和声明清单。原仓库的锁文件和已安装 SDK 保持不变。

在 xlang 仓库根目录执行。将 `$xl` 指向配套的命令行工具。以下输出目录须尚未创建。若要附带原有 SDK 中的七个迁移范例，请在打包命令末尾加上 `--legacy-sdk release/win_x64`。

```powershell
$preview = "dev/extlibs/xrt-integration/xwork4-20261226"
$root = "D:/xlang-preview/all25"
$xrt = "D:/git/xrt"
$xl = "D:/xlang-preview/plain/win_x64/xl.exe"
python -B "$preview/prepare_all.py" --xrt $xrt --out $root
python -B "$root/tools/stage_xrt_distribution.py" --xrt $xrt --out "$root-kit"
python -B "$root/tools/check_xrt_examples.py" --xl $xl --xrt $xrt --kit "$root-kit" --out "$root-checked"
python -B "$root/tools/check_xrt_sample_runs.py" --stage "$root-checked" --out "$root-run" --practice
```

`check_xrt_examples.py` 先联合导入 25 个包，再逐个检查范例及辅助源码。`--practice` 每包运行三个程序，分别验证 JIT 和独立构建。用 `--reviewed` 代替它可运行当前安装目录登记的全部程序。源码版有 856 个独立程序和 10 个配套文件，XMQTT 的网络和后台工作线程范例随原生版提供。

在 Windows 验收目录单独运行新范例时，使用下面的命令。Linux 使用对应平台的工具链和 `linux_x64/xl`。

```powershell
Push-Location "$root-checked/win_x64"
.\xl.exe run extlibs/xllm/examples/client_defaults.xl
.\xl.exe run extlibs/xllm-session/examples/compact_gain.xl
.\xl.exe run extlibs/xwork/examples/reconnect_model.xl
Pop-Location
```

## 复验迁移和性能程序

完整还原目录包括 `test/xrt/paired_sample.xl`。XCRON、XHTTP-Policy、XJWT 和 XOAUTH2 的性能程序都通过相对路径导入这份计数声明。还原时须保留 `test` 与 `lib` 的相对位置。

用上一节生成的源码版运行下列命令。第一条核对 HTTP 返回值所有权和 Redis 的本机分片、连接复用及超时行为。第二条在同一程序中导入 25 个包，成功后打印 `xrt import check`。

```powershell
$sourceXl = "$root-checked/win_x64/xl.exe"
python -B "$root/tools/check_xrt_migration.py" --xl $sourceXl --out "$root-migration"
& $sourceXl run "$root/test/cases/xlir_extlib_xrt25_imports.xl"
```

用配套的原生试用包测量 XCRON。将 `$nativeXl` 改为解压后的程序路径。每个程序在同一独立映像中提供手写 C 和 xlang 两种入口，分别测量表达式编译和匹配。复核时使用相同的参数和目录。

```powershell
$nativeXl = "D:/xlang-preview/win_x64/xl.exe"
python -B "$root/tools/check_xrt_bench.py" --xl $nativeXl --out "$root-cron" --package xcron --pairs 7 --warm 128
python -B "$root/tools/check_xrt_bench.py" --xl $nativeXl --out "$root-cron" --package xcron --pairs 7 --warm 128 --verify-only
```
