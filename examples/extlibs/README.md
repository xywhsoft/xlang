# 用三个扩展库生成拣货单

[pick_list.xl](pick_list.xl) 读取一份内置的 YAML 订单，创建并重新打开 LevelDB 库存，再用 PDFio 生成一页拣货单。订单号 `0042` 保留前导零。C-22 现货不足，D-01 没有库存记录，合计可拣 13 件、缺货 3 件。程序会重新打开 PDF 检查页数，并输出文件路径。每次运行都新建一个临时目录，保留库存与 PDF 方便查看。

## 在 Windows 上运行

从[验收进度](../../docs/extlib-api-parity.md)中找到 Windows x64 本地范例包，解压到独立目录。压缩包内有 15 个扩展库和一份中文索引。请保留现有安装目录。从仓库根目录打开新的 PowerShell 窗口，将 `$bundle` 改为解压后的目录。

```powershell
$xl = (Resolve-Path './release/win_x64/xl.exe').Path
$bundle = (Resolve-Path 'E:/xlang-ext15-20261221/examples/win104bundle').Path
$env:XLANG_PACKAGE_PATH = "$bundle/extlibs"
& $xl run "$bundle/pick_list.xl"
```

第一行应输出 `Pick 13 backorder 3`。第二行是 PDF 的完整路径。样例包含四行且每个货号只出现一次，按单页固定版式绘制。库存样例以一个字节保存各货号的数量，程序只做查询和统计。关闭该 PowerShell 窗口后，候选目录设置随之失效。

## 复核本地包

在同一窗口运行下列命令。请将 `$zip` 改为本地压缩包路径。第一条检查命令会核对索引、跨库范例、15 个包的清单和全部文件摘要。第二条会在临时目录中运行跨库范例，独立 AOT 只使用放在可执行文件旁的原生库。传入 `--output` 和一个新目录可保留两份 PDF 和测试记录。

```powershell
$zip = 'E:/xlang-ext15-20261221/xlang-ext15-win-x64-20261225-104.zip'
$receipt = 'dev/release-materials/provenance/extlib-api-parity-windows-examples-20261225-104.json'
python tools/assemble_extlib_windows_examples.py --receipt $receipt --zip $zip --verify
python tools/check_extlib_pick_list.py --cli $xl --bundle $bundle
```

要复现此包，把 `--verify` 换成 `--package-root "$bundle/extlibs"`，同时为 `--zip` 指定尚不存在的文件名。校验需要使用与打包时一致的工具、范例源码和验收记录。此前各库的单独验收结果见[范例索引](../../docs/extlib-example-index.md)。跨库范例单独统计。
