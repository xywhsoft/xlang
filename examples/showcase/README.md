# xlang 标杆应用

每项以一个用户能独立完成的工作流程验收。进入下一项前，核对工程入口、示例数据、核心流程、失败处理、使用说明和本地测试结果。已有项目优先核实和复用，测试使用独立数据。

| 顺序 | 项目 | 需要实际完成的操作 | 状态 |
| --- | --- | --- | --- |
| 01 | [表镜 · 桌面数据库管理工具](dbdesk/README.md) | 用 XUI 打开 SQLite，浏览表格，编辑并核对事务，导入和导出 CSV | Windows x64 已验收 |
| 02 | [沿岸 · 完整博客及管理后台](journal/README.md) | 在 [xadmin 教学工程](../network/blog.xl) 的基础上，用 xs、模板和对象映射完成多用户内容的撰写、审核、发布、检索和管理 | Windows x64 已验收 |
| 03 | [墨页 · AI 桌面助手](assistant/README.md) | 在 XUI 中进行可取消的流式对话，检索本地资料，确认并调用 MCP 工具 | Windows x64 已验收，模型使用回环夹具 |
| 04 | [签收簿 · 自动化办公工具](office/README.md) | 在可复查的批处理流程中读取 Excel、PDF 与扫描件，通过 OCR 提取信息，在本机浏览器表单中校验并导出报告 | Windows x64 已验收 |
| 05 | [月笺 · 跨平台记账软件](ledger/README.md) | 在桌面和 Android 上记账、分类、查阅图表，使用 SQLite 离线保存并验证跨设备同步与冲突处理 | Windows 已验收，Android 包已验证，待设备实测 |
| 06 | [脉冲台 · 数字电路模拟器](circuit/README.md) | 在 XGE 与 XUI 中放置和连接原版器件，观察时钟波形并跨进程恢复存档 | Windows x64 已验收，构建依赖本地 demo2 源码 |
| 07 | [潮灯邮路 · 可扩展的原创游戏](tidepost/README.md) | 通过 XGE 逐岛投递并返港，装载资源、脚本和示例模组，验证启停和存档兼容性 | Windows x64 已验收，脚本模组需要本机 SDK |
| 08 | [工尺 · xlang 开发工具](xlens/README.md) | 创建和管理工程，接入编译器 API 与 LSP，定位诊断、运行程序并启用示例插件 | Windows x64 已验收 |
| 09 | [同页 · 实时协作看板](board/README.md) | 用两个窗口同步分配、推进和完成卡片，验证旧版本冲突与持久化 | Windows x64 与 Chrome 已验收 |
| 10 | [拾影 · 本地图像整理](photodesk/README.md) | 离线对照副本和近似图，勾选后导出原图，保留源目录 | Windows x64 与 Chrome 已验收 |
| 11 | [纸舟 · 离线文档发布](press/README.md) | 检查 Markdown 章节和链接，发布单文件手册，全文搜索、翻页和打印 | Windows x64 与 Chrome 已验收 |
| 12 | [留席 · 阅览室预约服务](seat/README.md) | 用两个窗口预约同一座位，核对冲突、重复提交、取消与持久化 | Windows x64 与 Chrome 已验收 |
| 13 | [接力 · TCP 任务队列](dispatch/README.md) | 多客户端长连接派发任务，断线重投、确认并重启读取回执 | Windows x64 独立程序已验收 |
| 14 | [雨尺 · UDP 多站雨量采集](weatherhub/README.md) | 多发送端采集、去重、识别缺测、滚动统计和重启恢复 | Windows x64 独立程序已验收 |

## 第三期 · 网络服务

[网络服务学习路线](NETWORK.md)列出七个本机服务的端口、协议、关键源码和实验步骤。从标准库开始可选雨尺与接力，从 xs 与 xweb 开始可选留席与沿岸。所有监听地址都限于本机。

| 已有项目 | 本期改进 |
| --- | --- |
| 表镜 | 分批导出筛选后的 JSON Lines，保留列序与前导零 |
| 沿岸 | 按编号读取公开文章 JSON，区分未发布、改稿和下架 |
| 墨页 | 取回上次提问及所附摘录，保护草稿，等待手动重发 |
| 签收簿 | 按复核原因汇总，点击原始行号定位明细 |
| 月笺 | 按剩余天数计算每天可用金额，包含闰日和跨年边界 |
| 脉冲台 | 显示每个探针最长的连续高低电平样本数 |
| 潮灯邮路 | 连续撤销与重做，改道后清空旧航步 |
| 工尺 | inventory 核对遗漏、重复登记及缺失源码 |
| 同页 | 以一条 WebSocket 消息领取待办，核对版本并广播 |
| 拾影 | 本机 HTTP 选片预览，限定只读页面和编号缩略图 |
| 纸舟 | HTTP 手册预览、HEAD 与 ETag 条件请求 |

### 第三期验收结果

Windows x64 共验证 14 个工程、57 个步骤。[第三期验收记录](../../dev/release-materials/provenance/showcase-iii-20261229.json)按工程列出通过步骤和耗时，并保留整轮失败项与后续复验记录。单独执行 `--network` 时，7 个应用的 15 步全部通过。它们也在整轮验收中通过，计入 57 步。

整轮有 12 个工程直接通过，共 55 步。签收簿遇到 Chrome 输入超时，九条样单全部留待复核。将每项输入和点击的等待上限延长到 30 秒后，正常场景登记两行、复核七行，浏览器不可用时九行均保留。潮灯邮路完成回放后，PowerShell 找不到 Get-FileHash。改用 .NET 直接校验 RGBA 数据后，重新构建并通过九帧检查。另用测试数据确认能拒绝重复、错误颜色和截断的画面。

汇总时重新核对 14 项输入、统一验收脚本、SDK 中的 xl.exe、xlc.dll、xlangs.exe 和脉冲台的 14 份 demo2 依赖。网络服务使用真实本机回环连接，未做公网部署或压力测试。墨页使用本机流式模型夹具与实际 MCP 子进程。月笺已核验 Android 调试包的签名、16 KiB 对齐、原生入口和字体，仍待设备实测。

## 第二期验收

第二期为原有八项增加功能，新增三个独立工程。想练习网络服务，可以先从[同页](board/README.md)的 WebSocket 消息和断线恢复入手，再看[沿岸](journal/README.md)的多角色审核与 HTTP 订阅。想直接处理本地文件，可以先运行拾影或纸舟的 demo 命令。

| 工程 | 本期工作 | 进度 |
| --- | --- | --- |
| 表镜 | 跨页筛选与导出 | 已通过 111 行匹配与界面回归 |
| 沿岸 | 公开内容订阅 | 已通过四会话与 Chrome 复测 |
| 墨页 | 多来源资料检索 | 已通过列表排序、选择引用与工具复测 |
| 签收簿 | 复核清单 | 已通过 Excel 回读、OCR 与浏览器复测 |
| 月笺 | 月度预算 | 已通过 Windows 数据、竖屏触点与 Android 打包复验 |
| 脉冲台 | 波形分析 | 已通过 32 次采样、确定边沿及五帧回归 |
| 潮灯邮路 | 航程回放 | 已通过存档保护、海流回放与九帧复测 |
| 工尺 | 多工程检查 | 已通过故障隔离与 JSON 报告回归 |
| 同页 | WebSocket 实时协作 | 已通过双窗口与数据回归 |
| 拾影 | 本地图像整理 | 已通过离线选片、原图复制和失败清理 |
| 纸舟 | 离线文档发布 | 已通过断链检查、单文件搬移、检索和打印 |

Windows x64 共验证 11 个工程、34 个步骤。[第二期验收记录](../../dev/release-materials/provenance/showcase-ii-20261229.json)保留各步骤名称、耗时、输入摘要和原始记录的文件名与摘要。统一执行时，10 个工程完成了 28 步，月笺在编译 Android 原生库时达到 600 秒时限，首次单独重试时临时目标文件仍被占用。月笺随后使用仓库打包脚本，把编译时限设为 1800 秒，单独重跑 6 步全部通过。重新打包约 747 秒。签名、16 KiB 对齐、原生入口及随包字体均已检查。

汇总时逐项核对了当前源码、验收脚本、三份 SDK 可执行文件及 14 份 demo2 依赖。Android 仍需真机或模拟器复测。墨页使用本机模型测试服务和实际 MCP 工具，签收簿只在本机提交样单。验收不涉及线上账号或业务数据。

## 打开工程

每个目录里都有一个可单独打开的 .xlp 工程。清单登记了各项目的 xlang 和 C 文件，包括独立的测试入口、模组脚本和工尺插件。编译时从 main.xl 加载依赖。登记独立入口只为方便在 IDE 中查看源码。

从仓库根目录运行以下命令即可打开表镜的内存示例。随后可以在工尺中查看表镜的文件登记。构建工尺时使用一个新目录。

~~~powershell
if (($env:PATHEXT -split ";") -notcontains ".EXE") { $env:PATHEXT = ".EXE;" + $env:PATHEXT }
$xl = ".\release\win_x64\xl.exe"
& $xl run .\examples\showcase\dbdesk\dbdesk.xlp
$tools = New-Item -ItemType Directory (Join-Path ".\build\showcase" ("tools-" + [guid]::NewGuid().ToString("N")))
$lens = Join-Path $tools.FullName "xlens.exe"
& $xl build .\examples\showcase\xlens\xlens.xlp -o $lens | Out-Host
if ($LASTEXITCODE -ne 0) { throw "XLens build failed" }
& $lens info .\examples\showcase\dbdesk\dbdesk.xlp
~~~

沿岸、墨页和签收簿需要各自的依赖。月笺、脉冲台和潮灯邮路的构建脚本还会准备字体、器件或游戏素材。启动命令和数据位置见上表的项目链接。

## 第二期新应用快速上手

在仓库根目录运行同页，在两个窗口打开控制台打印的本机网址。新建一张卡片并在另一个窗口推进它。按 Ctrl+C 停止，工作文件保留在 $work 目录。拾影和纸舟可在另一个 PowerShell 窗口单独运行。

~~~powershell
$xl = ".\release\win_x64\xl.exe"
$work = Join-Path $env:TEMP ("board-" + [guid]::NewGuid().ToString("N"))
New-Item -ItemType Directory $work | Out-Null
& $xl run .\examples\showcase\board\board.xlp -- --port=0 "--file=$work\board.json"
~~~

运行下面的命令可打开两个离线页面。拾影会在样图中区分副本与相似候选，纸舟可以用「退潮」检索观察日志。两项都只在新目录里写入演示文件。保留目录即可离线复看。

~~~powershell
$xl = ".\release\win_x64\xl.exe"
foreach ($app in "photodesk","press") {
    $dest = Join-Path $env:TEMP ($app + "-" + [guid]::NewGuid().ToString("N"))
    & $xl run ".\examples\showcase\$app\$app.xlp" -- demo $dest
    if ($LASTEXITCODE -ne 0) { throw "无法生成 $app 示例" }
    Invoke-Item "$dest\index.html"
}
~~~

## 第一期验收

八个工程均已完成。Windows x64 统一回归的 24 个步骤全部通过，其中月笺复用刚生成的 ARM64 调试包。另从源码单独执行月笺全流程，包含重新打包的 6 个步骤也全部通过。两轮的工程输入、SDK 和 APK 摘要已复核，脉冲台的实际依赖与登记指纹一致。下一步是在空白 Android 测试设备上复测月笺的旋转、重启和双向同步。

表镜已完成 Windows x64 的数据回归及离屏界面检查。脚本和 Clang 静态程序均正常退出。TCC 动态版使用配套图形库通过，默认 TCC 静态链接的已知限制见[构建说明](dbdesk/README.md)。数据检查包括 203 行三页结果、错误 CSV 回滚、提交与重开、只读与关窗回滚。离屏检查调用真实控件和命令处理器，未自动点击系统窗口。

沿岸已完成 Windows x64 脚本与 Clang 独立程序验证。模型检查覆盖编辑冲突、重启与发布快照。四个客户端完成 HTTP 回环验证。Chrome 实测作者和访客使用 390 像素视口，管理员使用 1180 像素视口，覆盖发稿、审核、搜索、详情、审计与撤稿。运行说明见[博客工程](journal/README.md)。

墨页已在 Windows x64 完成脚本与 Clang 独立程序检查。回环模型服务验证首段增量、挂起取消、历史和工具回传。真实 MCP 计数器通过批准与拒绝检查。两种运行方式的窗口像素一致。未调用付费或真实推理服务，详见[助手说明](assistant/README.md)。

签收簿已在 Windows x64 上核对 Excel、PDF 与扫描件。9 条样单取得 2 条 Chrome 本机回执，7 条待复核。浏览器不可用时保留了 9 条核对结果。脚本版与 TCC 动态版报告一致，未访问外部业务系统。详见[运行记录](office/README.md)。

月笺已通过 Windows 脚本和 Clang 程序的数据与 XUI 触点测试，以及隔离剪贴板的双向同步。Android ARM64 调试 APK 已检查架构、入口、资源、签名和对齐。当前环境没有可用 Android 设备或模拟器，[设备复测仍待完成](ledger/README.md)。

脉冲台已通过 demo2 原版数字引擎回归、工作台双进程存档测试和五帧触点回放。TCC 与 Clang 输出像素完全一致，独立程序在中文路径完成缩放和关闭。没有修改原游戏或玩家数据。复现构建需匹配的 [demo2 依赖](circuit/README.md)。

潮灯邮路已验证原版五关和模组三关的最短航线、VFS 资源叠加、xlang 脚本、进度保护和切换续玩。九帧图形回放通过，正式窗口经方向键消息完成首关并保存最短航程。详见[游戏运行与扩展说明](tidepost/README.md)。

工尺已在 TCC 与 Clang 下完成工程创建、文件登记、独立程序运行、xlc.dll 快照诊断、语言服务器跨文件跳转与插件回归。语言服务与插件均启动实际子进程。详见[工尺使用说明](xlens/README.md)。

## 批量回归

在仓库根目录用完整 Windows x64 SDK 执行 [verify.py](verify.py)。可先选表镜和工尺，确认编译器、图形库、语言服务与工具目录可用。每次执行创建独立临时目录，并在退出前自动清理。

~~~powershell
$py = ".\release\win_x64\toolchains\apk\python\python.exe"
$verify = ".\examples\showcase\verify.py"
& $py -I -B -X utf8 $verify --only dbdesk xlens
# 仅验证第三期三个新应用
& $py -I -B -X utf8 $verify --only seat dispatch weatherhub
# 验证全部七个本机网络服务
& $py -I -B -X utf8 $verify --network
~~~

全部工程还要准备以下本机依赖，脚本不会安装软件或下载模型。

- 留席和沿岸均需按[沿岸说明](journal/README.md)准备课程锁定的包。需要 Node.js、Playwright 模块和本机 Chrome 或 Edge。浏览器路径可通过 XCDP_BROWSER 指定，模块路径通过 --playwright 指定。
- 同页、拾影和纸舟的浏览器回归也需要 Node.js、Playwright 和 Chrome 或 Edge。使用预览成品时无需 Node.js。拾影需要 SDK 中的 stb_image、stb_image_resize2、stb_image_write 和 imagehash。纸舟需要 md4c。
- 按[签收簿说明](office/README.md)设置 OFFICE_PYTHON，指向已安装 pypdf 的解释器。另需 SDK 中的 RapidOCR 模型与 xbot.web。
- 月笺使用 gcc.exe 编译隔离剪贴板测试，并使用 SDK 中的 Android 工具链。默认重新生成调试 APK。也可以传入 --apk 和已有 APK 的路径，检查指定包。
- 准备 [demo2 依赖](circuit/README.md)，用 CIRCUIT_DEMO2 指向它的目录。脚本读取 game 中的器件和引擎。游戏及模组测试仅运行随附脚本。
- 验收脚本通过 XL_SHOWCASE_WORK 让测试使用临时程序和资源副本。检查不覆盖 build/showcase 中的个人安装。账本、站点、工作台存档及游戏进度均使用隔离数据。需要保留调试 APK、示例工作簿或报告时，请按对应应用说明单独构建或运行 Demo。

~~~powershell
# 按各项目说明准备依赖后运行全部项目
& $py -I -B -X utf8 $verify
# 也可单独执行办公测试，或指定月笺调试包
& $py -I -B -X utf8 $verify --only office --python $env:OFFICE_PYTHON
$apk = Get-ChildItem .\build\showcase\ledger\Yuejian-*.apk | Sort-Object LastWriteTime -Descending | Select-Object -First 1
& $py -I -B -X utf8 $verify --only ledger --apk $apk.FullName
~~~

退出码 0 代表选中项目都通过。终端首尾会显示系统临时目录下的 `xlang-showcase-<随机编号>.json` 路径。文件记录每个步骤的退出码、预期标记、缺失标记、耗时与输入文件摘要。selected 列出本轮选中工程，runnerStable 表示验收脚本前后是否一致。脚本比较每项测试前后的源码摘要和整轮执行前后的 xl.exe、xlc.dll、xlangs.exe 摘要，发现变化会判定失败。sameDemo2Inputs 表示所用游戏依赖是否与验收清单一致。androidDeviceTested 固定为 false，设备复测另按[月笺步骤](ledger/README.md)进行。签收簿还会逐行比对复核工作簿和 JSON 报告，检查完毕即清理本轮样单。
