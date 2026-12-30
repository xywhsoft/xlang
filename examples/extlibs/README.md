# xlang 跨库范例

## 估算会话压缩后的摘要空间

[session_budget.xl](session_budget.xl) 用 XLLM 和 XLLM-Session 比较两种压缩计划。程序只使用本地对话，不需要模型账户。请将 `$xl` 指向 [XRT 938 第三版试用包](../../docs/xrt-extension-integration.md#当前候选进度)中的 `xl.exe`，在没有设置 `XLANG_PACKAGE_PATH` 或 `XLANG_SDK_ROOT` 的终端里从仓库根目录运行。此例独立于下方的 15 库范例包。

```powershell
& $xl run examples/extlibs/session_budget.xl
```

```text
input budget 6500
estimate unavailable
summary fits
reduce summary
```

普通计划没有估算值。前缀计划保留最近一轮对话后，预计还能容纳 256 个令牌的摘要。若摘要本身就占满 6,500 个令牌，必须先缩短它。详见[如何计算可用空间](../../docs/xrt-model-4-migration.md#为下一次请求预留摘要空间)。

## 生成拣货单

[pick_list.xl](pick_list.xl) 读取一份内置的 YAML 订单，创建并重新打开 LevelDB 库存，再用 PDFio 生成一页拣货单。订单号 `0042` 保留前导零。C-22 现货不足，D-01 没有库存记录，合计可拣 13 件、缺货 3 件。程序会重新打开 PDF 检查页数，并输出文件路径。每次运行都新建一个临时目录，保留库存与 PDF 方便查看。

## 在 Windows 上运行

从[验收进度](../../docs/extlib-api-parity.md)中找到 Windows x64 本地范例包，解压到独立目录。压缩包内有 15 个扩展库和一份中文索引。请保留现有安装目录。从仓库根目录打开新的 PowerShell 窗口，将 `$bundle` 改为解压后的目录。

```powershell
$xl = (Resolve-Path './release/win_x64/xl.exe').Path
$bundle = (Resolve-Path 'E:/xlang-ext15-20261221/examples/win112bundle').Path
$env:XLANG_PACKAGE_PATH = "$bundle/extlibs"
& $xl run "$bundle/pick_list.xl"
```

第一行应输出 `Pick 13 backorder 3`。第二行是 PDF 的完整路径。样例包含四行且每个货号只出现一次，按单页固定版式绘制。库存样例以一个字节保存各货号的数量，程序只做查询和统计。关闭该 PowerShell 窗口后，候选目录设置随之失效。

## 离线检索工单

[工单检索](ticket_search.xl)使用三个扩展库。MongoDB 将工单号和标题编码为 BSON，
Jieba 的搜索模式生成词条，RocksDB 把原文与倒排索引一次写入。检索前关闭并重新打开数据库。
本例在单独的临时目录建库，结束时清理，无需启动 MongoDB 服务。输入是三张固定工单，
示范的是首次导入。对已经建立的索引修改标题时还需删除旧词条。

在仓库根目录设置 `XLANG_PACKAGE_PATH` 指向一个含这三个库的候选目录，然后运行以下命令。
在含有 `ticket_search.xl` 的解压目录中运行时，可将脚本路径改为 `./ticket_search.xl`。

```powershell
& $xl run ./examples/extlibs/ticket_search.xl
$env:XLANG_TICKET_TERM = '南京市'
& $xl run ./examples/extlibs/ticket_search.xl
```

默认检索“长江大桥”，结果为 0042 和 0044。工单 0044 的标题中该词出现两次，仍只返回一条。
第二次检索“南京市”，结果为 0042 和 0043。检索“隧道”会提示没有匹配的工单。
索引只匹配分出的完整词条，按保留前导零的工单号排序。关闭该 PowerShell 窗口即可结束设置。
独立 AOT 运行时，将三个库的原生 DLL 放在程序旁，设置 `XLANG_JIEBA_DICT` 指向
`jieba/resources` 词典目录。

## 生成装车复核卡

[dispatch_card.xl](dispatch_card.xl) 在 Windows 上使用四个扩展库，无需连接数据库。
YAML 路径访问器跳过归档订单，MongoDB 的 BSON 文档将当前订单转成可交接的字节包。
Sciter 用内存位图绘制两排货位，PDFio 写入一页复核卡。程序重新打开文件，逐个检查
24 个货位的中心颜色。货号 N12 应在 06 号闸口装入 18 托，剩余 6 个货位为空。

需要 YAML 2.57.0、MongoDB 2.47.0、Sciter 2.38.0 和 PDF 2.18.0 对应的候选包。
使用上面的 PowerShell 窗口和已解压的配套范例包。

```powershell
$env:XLANG_SCITER_ENGINES = "$bundle/extlibs/sciter/resources"
& $xl run "$bundle/dispatch_card.xl"
```

第一行应输出 `Dispatch N12 gate 06 loaded 18/24`，第二行是 PDF 的完整路径。
修改 `main` 中的 `loaded` 可观察货位变化，允许 0 到 24。复核命令需要原始范例，
试验时请另存副本。

## 复核本地包

在同一窗口运行下列命令。请将 `$zip` 改为本地压缩包路径。第一条检查命令会核对索引、跨库范例、15 个包的清单和全部文件摘要。后三条分别运行拣货单、装车复核卡和工单检索。独立 AOT 使用放在程序旁的原生库和配套资源。为任一 PDF 检查命令传入 `--output` 和一个新目录可保留两份 PDF 和测试记录。

```powershell
$zip = 'E:/xlang-ext15-20261221/xlang-ext15-win-x64-20261225-112.zip'
$receipt = 'dev/release-materials/provenance/extlib-api-parity-windows-examples-20261225-112.json'
python tools/assemble_extlib_windows_examples.py --receipt $receipt --zip $zip --verify
python tools/check_extlib_pick_list.py --cli $xl --bundle $bundle
python tools/check_extlib_pick_list.py --example dispatch_card --cli $xl --bundle $bundle
python tools/check_extlib_ticket_search.py --cli $xl --bundle $bundle
```

要复现此包，把 `--verify` 换成 `--package-root "$bundle/extlibs"`，同时为 `--zip` 指定尚不存在的文件名。校验需要使用与打包时一致的工具、范例源码和验收记录。此前各库的单独验收结果见[范例索引](../../docs/extlib-example-index.md)。跨库范例单独统计。
