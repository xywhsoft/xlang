# pdfium 2.2.0

使用 [PDFium 162.0.8230.0](https://github.com/bblanchon/pdfium-binaries/releases/tag/chromium/8230) 读取 PDF，提取和定位文字、渲染页面、合并和重排页面并导出 PDF。Windows x64 包包含 PDFium 动态库、配套许可和 xlang 接口。

## 读取和渲染

```xl
import pdfium

func main(...) as int
    auto doc = pdfium.load("样张.pdf")
    try
        println(doc.pageCount())
        println(doc.text(0))
        auto image = doc.render(0, 144)
        try
            image.save("首页.bmp")
        finally
            image.close()
        end
    finally
        doc.close()
    end
    return 0
end
```

[命令行范例](examples/preview.xl)接受输入 PDF 和输出 BMP 两个路径。输出路径可以是新文件，也可以是允许覆盖的现有文件。

## 搜索和定位文字

在包目录运行[搜索范例](examples/search.xl)时给出文件和关键词，例如 `xl run examples/search.xl -- 样张.pdf 茶`。每个结果输出从 1 开始的页码、字符起点、实际匹配的原文和矩形数。

```xl
import pdfium

auto doc = pdfium.load("样张.pdf")
try
    for hit in doc.search(0, "field", wholeWord=true)
        println(hit.text)
        for box in hit.boxes
            println(box.left, box.top, box.right, box.bottom)
        end
    end
finally
    doc.close()
end
```

- `doc.search(page, query, matchCase=false, wholeWord=false, limit=1000)` 返回该页的 `array<Match>`。默认忽略大小写，允许命中单词的一部分。按 [PDFium 文本搜索规则](https://pdfium.googlesource.com/pdfium/+/refs/heads/main/public/fpdf_text.h) 从页首向后查找，匹配互不重叠。空白页或没有结果时返回空数组。
- 每个结果的 `page` 和 `start` 都从 0 开始，`length` 是 PDFium 的字符数。字符索引包含引擎生成的空白与换行，不能用作 UTF-8 字节偏移。直接读取 `text` 可取得实际命中的文字，跨行时可能包含换行符。
- `boxes` 是该匹配的页面矩形列表。每个 `TextBox` 提供 `left`、`top`、`right`、`bottom`。跨行时可能有多个矩形。单位为 PDF 页面坐标中的点，纵轴向上。映射到位图还需考虑裁剪、页面旋转和像素尺寸。关闭文档不影响已有结果。
- 关键词不能只含空白、包含 NUL 或超过 32,768 个 UTF-16 码元。limit 接受 1 到 10,000。非法参数抛出 ValueError。结果多于 limit 或累计超过 100,000 个矩形时抛出 RangeError。见[搜索与生命周期测试](test/matches.xl)。

## 抽页、合并和保存

[合并范例](examples/pages.xl)依次读取多个文件，将所有页面写入新的 PDF。在包目录运行 `xl run examples/pages.xl -- 合集.pdf 甲.pdf 乙.pdf`。第一个参数为输出路径，请与输入文件分开。保存会覆盖已有的目标文件。

```xl
import pdfium

auto source = pdfium.load("样张.pdf")
auto book = pdfium.Document()
try
    book.importPages(source, [1,0,1])
    source.close()
    book.rotate(2, -90)
    book.insertBlank(288, 180, at=1)
    book.movePages([3,0], 1)
    book.deletePage(2)
    book.save("整理版.pdf")
finally
    book.close()
    source.close()
end
```

- `Document()` 创建空文档。也可直接修改已读入的普通 PDF。编辑发生在内存中，只有调用 `save` 才写文件。删除最后一页后可以继续添加页面，空文档不能保存。
- `importPages(source, pages=null, at=-1)` 从另一个文档复制页面。省略页号数组时复制全部页面。可重复指定同一页，副本可分别旋转。页号从 0 开始，at 表示插入位置，-1 或当前页数均表示追加。不能把自身作为来源。`extract(pages)` 返回只含所选页面的新文档。复制后即可关闭来源。
- `movePages(pages, at)` 先取出不重复的指定页，再按数组所给的顺序插入。at 按取出后的页序计算，可取 0 到剩余页数。`deletePage(page)` 删除指定页。`insertBlank(width, height, at=-1)` 插入空白页，宽高为 0.01 到 1,000,000 点之间的有限数。
- `rotation(page)` 返回顺时针角度，取值为 0、90、180、270。`rotate(page, degrees)` 在已有角度上增加 90 的整数倍，负值表示逆时针。
- `toBytes(maxBytes=268435456)` 返回独立的 PDF 字节，`save(filename, maxBytes=268435456)` 序列化成功后原子写入。输出限制为 1 字节到 256 MiB，超限抛出 `RangeError`，已有文件保持不变。限制只针对输出长度，解析和复制页面还会占用内存。
- 每次选择 1 到 10,000 页，插入后总页数最多 100,000。越界、无效角度、重复移动同一页抛出 `ValueError`。见[页面往返](test/edit.xl)与[错误处理](test/edit_errors.xl)。
- `canEdit()` 对受口令保护的文档返回 false。这类文档只读，不能作为导入来源。复制的单位是页面，目录书签、跨页链接、表单逻辑、文档级元数据和签名不保证保留。删页不保证清除文件内的底层对象，请勿用于敏感内容脱敏。

## 接口

- `load(filename, password="")` 读取文件，`Document(data, password="")` 从 bytes 打开文档。文档持有内容副本，限制为 256 MiB。需要口令的文档由调用方提供口令。无法解析、口令不匹配或没有页面时抛出 `ValueError`。
- `pageCount()` 返回总页数。页码从 0 开始。`width(page)` 和 `height(page)` 的单位为点，72 点对应 1 英寸。
- `text(page)` 提取原有文字层，保留 PDFium 判断的空白和换行。空页返回空字符串。字体没有 Unicode 映射时可能产生替代字符。扫描图片需要另行做 OCR。
- `render(page, dpi=96, annotations=true, grayscale=false)` 返回独立的 `Bitmap`。分辨率范围为 1 到 2400 DPI，尺寸向上取整，单边最多 16384 像素，总计最多 16777216 像素。注释使用 PDFium 的 `FPDF_ANNOT` 标志，未实现交互式表单环境。
- `Bitmap.width()` 和 `height()` 返回像素尺寸。`bgra()` 为白底、从上到下的连续 BGRA 数据，每行占宽度乘 4 字节。`bmp()` 返回完整 32 位 BMP 文件字节，`save(filename)` 原子写入 BMP。
- 文档及位图都可重复 `close()`，关闭后再访问会抛出 `RuntimeError`。文档关闭不影响已渲染的位图。原生层对 PDFium 调用加锁，同一对象应串行使用，避免在操作过程中从其他线程关闭对象。
- 保留原六个名称查询接口和 `dpiScaleX1000`。名称表沿用 1.0 的编号。当前仅支持 Windows x64，尚未提供段落内文字编辑或交互表单功能。

## 复验

从仓库根目录运行。构建需要 Python 3.12 以上和 MinGW G++。测试使用 ReportLab、pypdf 及其 AES 依赖、Pillow、pdfplumber、Poppler 的 `pdftoppm` 和支持中文的 TrueType 字体。默认使用系统的 `Deng.ttf`，可通过 `--font` 指定其他兼容字体。

```powershell
python -B tools/core_package_store.py --store D:/xlang-dev-materials/core-extlibs/packages --check pdfium --fetch
```

验证器核对 SDK 的 SHA-256，独立构建两个归档。在解包目录运行静态检查、JIT 和 AOT。核对中文文本、空白页、口令文档、非法页码和超限尺寸。用 pdfplumber 独立核对 13 个匹配的文字和位置，另测跨行、大小写和全词匹配。用 Poppler 对照彩色和灰度像素，用 Pillow 解码 BMP 并检查原始字节和行方向。另用 pypdf 独立构造更新、抽页、重排和合并的预期结果，每种执行方式核对 14 页的文字、页面尺寸、旋转及 Poppler 渲染的全部 RGB 像素。验证目录自动清理，保留已核对的归档和小型记录。

试用时解开候选归档，将 `XLANG_PACKAGE_PATH` 指向其中的 `extlibs`。AOT 部署需要将 `pdfium/native` 的两个 DLL 同时放在程序旁，运行时无需 Python 或 Poppler。
