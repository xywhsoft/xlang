# 签收簿 · 收货核对

签收簿把单号、应收数量和凭证文件名从 Excel 清单读入，逐行检查，再交给凭证核对和本机表单。原表和凭证只读。

## 从样单开始

[工程入口](office.xlp)使用 Windows x64 xlang SDK 和其中的 zip、xml.etree、pdf、rapidocr、xbot.web。准备本机 Chrome 或 Edge，并指定一个安装了 pypdf 的 Python 解释器。PowerShell 脚本通过绝对路径运行程序，不安装依赖。以下示例使用单独的 Python 虚拟环境。若已有解释器，直接设置 OFFICE_PYTHON 即可。

~~~powershell
python -m venv .\build\office-python
$env:OFFICE_PYTHON = (Resolve-Path ".\build\office-python\Scripts\python.exe").Path
& $env:OFFICE_PYTHON -m pip install pypdf==6.21.4
$env:XCDP_BROWSER = "C:\Program Files\Google\Chrome\Application\chrome.exe"
$office = ".\examples\showcase\office\office.ps1"
& $office Demo
~~~

演示将创建新批次目录，生成清单、两份单页 PDF 和教学用的 PNG。浏览器在临时用户目录中以无头模式运行。程序把符合条件的单号和数量逐行填入[内置表单](register.xl)，点击登记，再核对页面回执和明细条数。每次填入单号、填入数量和点击登记分别最多等待 30 秒。若某一步超时，停止本批登记，保留已经核对的回执并将其余行送回复核，不自动重复点击。表单通过 data URL 打开，不连接外部业务站点。LOCAL 回执仅表示本机校验通过，不能充当仓库或物流平台的实际签收记录。

打开打印出的 report.html，按 Excel 行号查阅。演示批次的 results 目录还包含机器可读的 report.json 和本机表单截图 receipts.png。核对实物时应保留原始清单与凭证，单独保存修正后的版本。

## 处理自己的清单

~~~powershell
& $office Run -Workbook "D:\收货\批次一\orders.xlsx" -OutputFolder "D:\收货\批次一\核对结果"
~~~

输出目录必须为新路径，父目录需要存在。运行不会改写原件。省略输出目录时，脚本会在 build/showcase/office 下创建唯一目录。正常批次只写 HTML 和 JSON，不保存浏览器截图。报告含单号和识别内容，请按原始清单的保密要求保存。

[凭证读取](proofs.xl)支持 8 MiB 以内的单页未加密文本 PDF 及 PNG、JPG、JPEG。每张只含一个单号和一个正整数数量，例如 BOX-17 24。可用空白、换行或分号分隔。单号与大小写需完全匹配。带额外文字、多项商品、无文本层的 PDF 或无法识别的图像需人工复核。扫描 PDF 可先逐张转成图片，再在清单中填入新文件名。PDF 文本通过独立 Python 进程读取，图像由本机 RapidOCR 模型处理。OCR 可能读错，核对时可查看「凭证原文」一栏的识别结果，最多展示 160 个字符。

实际运行的退出码 0 表示所有记录均获本机回执，3 表示至少一条需复核，2 表示浏览器流程未完成。最后两种情况仍会生成报告，未获得回执的记录都标为待复核。无法读取工作簿或创建输出目录时会在生成报告前报错。

## 完整检查

~~~powershell
& $office Check
~~~

这会依次执行读取器、凭证、完整演示和模拟浏览器不可用的检查。加载编译图形识别与浏览器驱动可能需要数分钟。也可单独运行以下命令，最后两项的输出路径应当未被使用。

~~~powershell
$xl = ".\release\win_x64\xl.exe"
$src = ".\examples\showcase\office"
& $xl run "$src\check_proofs.xl" -- $env:OFFICE_PYTHON
& $xl run "$src\office.xlp" -- demo .\sample-run $env:OFFICE_PYTHON $env:XCDP_BROWSER
& $xl run "$src\check_form.xl" -- .\sample-run\orders.xlsx $env:XCDP_BROWSER .\form.png
~~~

## 清单约定

将收货表单独保存为标准 Excel .xlsx。只接受常规单表路径 xl/worksheets/sheet1.xml。首行 A 至 C 列依次是「单号」「数量」「凭证」。其余列不参与处理。

| 单号 | 数量 | 凭证 |
| --- | ---: | --- |
| BOX-17 | 24 | slip.pdf |
| TEST | 123 | test123.png |

- 单号为 1 至 32 个英文字母、数字、横线或下划线。包含前导零时将该列保存为文本。重复检查忽略英文大小写，同组所有记录都暂停。
- 数量为 1 至 99999999 的十进制整数。请将公式粘贴为值。检查器不计算公式，也不采用公式缓存。
- 凭证填同一目录中的文件名，不能带路径。支持共享字符串、内联文本及普通数值。跳过全空行，最多 500 条，工作簿最多 16 MiB。只处理自己信任的业务文件。

## 读取器检查

~~~powershell
& .\release\win_x64\xl.exe run .\examples\showcase\office\check_orders.xl
~~~

[回归](check_orders.xl)在独立临时目录创建带共享字符串、富文本表头、数字和文字的 [Open XML 夹具](sample.xl)。测试后清理临时目录。追加 -- 和未占用的新路径可保留一份输入样单。Windows x64 SDK 实测输出 orders OK 9。使用独立的 openpyxl 3.1.5 只读重开，核对了表头、数量、前导零和公式。

## 动态版 EXE

在仓库根目录沿用上面的 $xl、$src 和环境变量，当前 Windows SDK 中 pdf 链接 xlang_pdf.dll，没有 Clang 静态链接库。它用于生成演示凭证。TCC 可以动态构建。保留现有 SDK，在 SDK 根目录中运行，确保 RapidOCR 能找到同目录的 extlibs 及模型。只在当前进程临时加入 PDF 依赖目录。

~~~powershell
$exe = Join-Path (Get-Location) "build\showcase\office\office.exe"
New-Item -ItemType Directory -Force (Split-Path $exe) | Out-Null
& $xl build "$src\office.xlp" --native-linkage dynamic -o $exe
$savePath = $env:PATH
$newBatch = Join-Path (Split-Path $exe) ("test-" + [Guid]::NewGuid().ToString("N"))
Push-Location ".\release\win_x64"
try {
    $env:PATH = (Resolve-Path ".\extlibs\pdf\native").Path + ";" + $savePath
    & $exe demo $newBatch $env:OFFICE_PYTHON $env:XCDP_BROWSER | Out-Host
    if ($LASTEXITCODE -ne 0) { throw "Demo failed" }
} finally {
    $env:PATH = $savePath
    Pop-Location
}
~~~

## 按原因定位原始行

打开 report.html，在「按原因复核」选择行号即可跳到明细。相同原因归在一起，行号沿用源 Excel 的位置，已取得回执的行不计入。report.json 的 reasons 数组同步提供 message 和 lines，可按原因分派给不同复核人。没有待处理行时数组为空。

## 只重新核对待处理行

含待复核行时，报告旁会生成 review.xlsx。可从 HTML 报告点击下载。前三列与原清单相同，后面附有原始行号、复核原因、凭证原文。已经取得回执的行不会再次进入清单。没有待复核行时不生成此文件。

把清单放在凭证所在目录，核对并修正前三列，保留「单号、数量、凭证」表头。遇到公式需从原表确认数值后手动填入。再次以 Run 模式读取这份文件并指定新的输出目录，程序会重新校验，不会自动覆盖原始清单或旧报告。复核列只供参考。单号和凭证内容用文本单元格写入，保留前导零。

Windows 回归核对两份工作簿的全部字段，正常流程有 7 条待复核，浏览器不可用时有 9 条。独立使用 openpyxl 回读测试文件，确认筛选范围、冻结首行、单号 0007 和以等号开头的纯文本。

## 实测记录

在 Windows x64 上使用本机 SDK、Python 3.12、pypdf 6.21.4、RapidOCR 及 Chrome。独立渲染了两张 PDF 样单，并通过 xbot.web 操作真实的无头 Chrome。9 条中，PDF 的 BOX-17 共 24 件、PNG 的 TEST 共 123 件被登记。其余 7 条分别为数量不一致、缺件、两条重复、空白图片、文件名越界和公式。用另一个 Chrome 会话打开报告，核对 9 行、2 条回执、7 条待复核和数量差异。独立表单回归首次受外层 180 秒时限影响，放宽等待后正常结束。动态版与脚本版演示的报告 JSON 字节一致。动态版处理已有样单时返回 3 并保留相同的 JSON，再次指定已存在的输出目录时返回 1，原报告完整。使用不存在的浏览器路径，实际清单模式返回 2，仍保留 9 行和已识别的内容。没有提交任何外部业务数据。

## 按件数对账

报告另列已登记件数、待复核行中可解析的申报件数、无有效数量的行数。待复核件数按清单逐行相加，包含重复单号和有争议的申报数量，不能直接入库。演示应得到 147 件已登记、98 件待复核申报、1 行数量无效。浏览器不可用时 245 件全部保留在待复核申报中。

## 第五期 · 按复核原因汇总件数

打开 report.html 的「按原因复核」，先看每组涉及多少有效申报件数，再按原始行号回查。空值、零、超长或非数字数量单列为无效行，不能据此推断实收为零。report.json 中 reasons 的 units、invalid 字段可供二次统计；各原因的 units 合计应等于 pendingUnits。

## 第六期 · 导出已登记回执

打开报告中的「下载已登记回执」，registered.xlsx 只收录拿到回执的行。按原始行号核对单号、申报数量、凭证、回执与凭证原文；单元格以文本保存，保留单号前导零。将此表留档，修正重提时只使用 review.xlsx。整批均待复核时不生成空的回执表。
