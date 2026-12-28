# pdf

PDF document I/O backed by PDFio. Open a PDF to read its title, version,
page count and page media dimensions. Create a new PDF and append
single-line text pages using the built-in Helvetica font. Use `close()` to
finalize a writable document and surface writer errors. Dimensions are in
points. The text page helper uses PDF's base font encoding.

`examples/document.xl` creates and reopens a PDF. Set `XLANG_PDF_FIXTURE` to
choose its output path. `test/integration.xl` verifies document metadata,
page sizes and error handling. Page rasterization and glyph-level text
extraction are outside this document I/O API.

## Creation options, streaming output and diagnostics

Pass `pdf.CreateOptions(version, mediaBox, cropBox)` after the title in
`pdf.create(path, title, options)`, `pdf.createTemporary(title, options)`
or `pdf.Document.createOutput(writer, title, options)`. The default version
is `"1.7"`. An explicit `null` version selects PDFio 1.6.6's default of
PDF 2.0. For PDF 2.0, PDFio moves deprecated document information such as
the title to the catalog's XMP metadata stream when closing the file.
Page rectangles are copied at creation. A page dictionary can override them.
Read the path of a temporary file with `filename()` before closing. The
caller owns the file and can remove it after closing.
On Windows the prepared SDK reads `TEMP` as UTF-16 and exposes a UTF-8
filename. The build uses `native/pdfio_windows_file.h` as a forced include
for the PDFio sources and links `native/pdfio_windows_file.c`. Compile
`ttf.c` separately as it has its own file operations. The native test
`test/windows_temp_native.c` uses that same helper and the prepared SDK.

The available versions are 1.3 through 1.7 and 2.0. PDFio also recognizes
PDF/A-1a, PDF/A-1b, PDF/A-2a, PDF/A-2b, PDF/A-2u, PDF/A-3a, PDF/A-3b,
PDF/A-3u and PDF/A-4. Selecting a profile alone cannot certify the finished
document. PCLm-1.0 requires file output.

The writer receives a borrowed `pdf.OutputChunk` valid for one callback.
Use `chunk.size` to inspect its length and `copy()` or `prefix(limit)` to
retain bytes. Return the number of bytes accepted as an `int64`. The bridge
retries the remaining bytes after a positive short write. Returning zero, a
negative count or a count larger than the chunk permanently fails the output.
The writer can run during page and stream operations and during `close()`.
Always close the document and discard partial output on failure.

An optional last argument to creation and open functions is an
`ErrorHandler(filename, message)`. Return `true` to allow PDFio to continue
on recoverable warnings. A fatal error still fails the operation. The
document retains callbacks through finalization. Avoid capturing the document
in its own callbacks. Re-entering the document during a callback is rejected,
including both source and destination during a copy.

See `examples/stream_output.xl` and the tests `output.xl` and `document_io.xl`.
Run each with `XLANG_PDF_FIXTURE` set to its basename plus `.pdf` in a shared
output directory. Run `python tools/check_pdf_output.py <directory>` from
the repository root with pypdf and its AES support to verify the generated
files independently. The SDK output patch handles indirect stream lengths
on non-seekable output and releases zlib state on failed final writes.

## Reading objects and streams

Use `Document.catalog()`, `page()`, `objectAt()` or `findObject()` to inspect
the graph of a document opened for reading. `objectAt()` and `page()` accept
zero-based indices. `findObject()` accepts a PDF object number. Dictionaries
and arrays expose type codes, names, text, counted binary values, numbers,
booleans, dates in Unix seconds and nested values. The type code distinguishes
a missing value from an explicit PDF null. Binary values and text returned to
xlang own their storage. Objects, dictionaries and arrays borrow native state
from their document and reject operations after its explicit close.

`Dictionary.iterateKeys(visitor)` calls the visitor synchronously with the
dictionary and an owned key string. Return `true` to continue or `false` to
stop. Exceptions propagate to the caller. Nested reads and key visits are
allowed. While PDFio holds the current entry, attempts to modify the same
document, open a stream on it or close it raise an error.

`PdfObject.openStream()` opens an individual object stream, and
`openPageStream()` selects a page content stream by index. Both accept a
`decode` flag. `ReadStream` exposes `read()`, `peek()`, `consume()` and `close()`.
PDFio permits one active stream per document. Close it before inspecting other
objects in the same document. Closing the document also closes its active
stream. Coordinate concurrent operations on a document in the caller.

`ReadStream.nextToken(bufferSize = 8192)` reads the next PDFio token as
owned bytes. It skips whitespace and comments. Literal strings retain the
opening parenthesis and resolve escapes. Hex strings retain the opening
angle bracket and omit whitespace. The buffer includes the terminator and
must hold at least three bytes. PDFio uses the same false result for EOF and
parse errors (including insufficient capacity), so both return `null`.
The stream may have advanced after a failed token read.

Use `nextTokenChecked(bufferSize = 8192)` to raise a RuntimeError when
PDFio reports a diagnostic during that call. A clean EOF returns null.
The document counts diagnostics even without an error handler. A handler
can still see the original message and throw its own exception. Returning
true from the handler does not suppress the checked operation's error.
Earlier diagnostics do not affect the next call. A silent EOF in PDFio
cannot be distinguished from a silent failure by this mechanism.

`readAll(maxBytes)` reads the remaining raw or decoded bytes of a general
content stream into owned storage. Supply a nonnegative limit in bytes.
The limit applies after decoding if the stream was opened with decode
enabled. On overflow the call consumes the allowed prefix, raises ValueError
and leaves the first excess byte available. PDFio diagnostics during reads
or the final peek raise RuntimeError. Close the stream after an error.
Use whole scanlines with `read(int(image.imageRowBytes()))` for decoded
image streams that require row alignment.

## 读取带透明度的图像

[印章范例](examples/stamp_coverage.xl)把带透明边缘的勾号画在浅绿色底色上，重新打开 PDF，核对 7 个不透明像素和 8 个半透明像素。运行时可用 `XLANG_PDF_FIXTURE` 指定输出文件。

`image.readImageRgba8(maxBytes)` 返回按行紧密排列的 RGBA 字节，每个像素 4 字节。灰度值复制到三个颜色通道。没有蒙版时透明度为 255。软蒙版、显式蒙版和色键都保留原始颜色和独立的透明度，不预乘颜色。返回的数据在文档关闭后仍可读取。

- 主图支持 1、2、4、8、16 位 `DeviceGray` 或 `DeviceRGB`，还支持下文列出的索引图像。可选的 `SMask` 必须是同尺寸灰度图，位深可独立选择。两者可分别使用未过滤的流或单个 `FlateDecode` 过滤器。
- `maxBytes` 限制最终像素数据大小，最大为 2147483647 字节。合并时还会暂存主图样本和蒙版。文档一次只打开一个流，读取时不要保留其他打开的流。只需检查主图时可使用逐行接口。
- 过滤器、颜色空间、位深、尺寸或显式映射不受支持，解码后多出数据，或输出超过上限时会抛出 `ValueError`。样本截断或解码器报告错误时会抛出 `RuntimeError`。额外数据检查受 PDFio 解码结果限制，不检查压缩流内部被解码器忽略的字节。

## 用色键让图标底色透明

[出库复核单](examples/check_marks.xl)把同一枚白色对勾画在两条不同底色的状态栏上。原图是 9 × 7 的单色位图，`colorKey` 取 `[0 0]`。重读时检查 18 个白色像素，其余 45 个像素透明。

- `createSampledImage`、`createIndexedImage` 和 `createIndexedImageWithPalette` 的可选参数 `colorKey` 接受本文件创建的 `PdfArray`。灰度或索引图传一对整数，RGB 顺序传三对，分别指定每个通道的下限和上限。上下限都包含在内，不能颠倒或超过位深可表示的范围。写入时同时指定 `alpha` 和 `colorKey` 会抛出 `ValueError`。
- `readImageRgba8` 支持直接或间接引用的 `Mask` 数组。它先比较原始样本，再应用 `Decode`、调色板和八位换算。所有通道都在范围内的像素才透明。索引图比较的是编码值。同一图像已有 `SMask` 时优先使用软蒙版。单独的模板图像只定义形状，使用下节的透明度接口读取。规则见 [ISO 32000-1 第 8.9.6.4 节及软蒙版说明](https://opensource.adobe.com/dc-acrobat-sdk-docs/standards/pdfstandards/pdf/PDF32000_2008.pdf#page=222)。

## 让两张标签共用一块镂空模板

[包裹竖放标记](examples/parcel_seals.xl)给同一订单的两件货物制作标签。第一张直接用白色绘制箭头，
第二张用同一块模板裁出双色图案。运行 `xl run examples/parcel_seals.xl`，默认写入
`parcel-seals.pdf`，也可以用 `XLANG_PDF_FIXTURE` 指定路径。重读后两张标签各有 26 个着色格。

- `doc.createStencil(packed, width, height, paintOne=false, interpolate=false)` 创建
  `ImageMask` 对象。每行从高位开始，每像素 1 位，行末填充到整字节。默认 0 绘制、1 透明。
  设 `paintOne=true` 时写入反向映射，1 绘制、0 透明。直接绘制使用当前非描边颜色。
  取值规则见 [Adobe PDF 参考手册第 4.8.5 节](https://opensource.adobe.com/dc-acrobat-sdk-docs/pdfstandards/pdfreference1.7old.pdf#page=350)。
- `createSampledImage`、`createIndexedImage` 和 `createIndexedImageWithPalette` 可传
  `explicitMask=stencil`。请使用同一文档中创建并写好流的模板对象。每幅主图只能选择
  `alpha`、`colorKey` 和 `explicitMask` 中的一种。底图和模板可以有不同分辨率。
- `stencil.readStencilAlpha8(maxBytes)` 按模板的原始尺寸返回每像素一个字节的透明度，
  255 表示绘制，0 表示保留背景。单独的模板没有固定颜色，调用 `readImageRgba8` 会抛出
  `ValueError`。两种读取方法都接受缺省位深或显式的 1 位，以及直接或间接的 `Decode` 数组。
- 读取带显式蒙版的主图时，`image.readImageRgba8(maxBytes)` 按主图像素中心取样，
  位于两个模板格的边界时取右边或下边的格。读回不会模拟渲染器的插值。打包后的模板数据和最终
  RGBA 数据各自受 `maxBytes` 限制。只支持未过滤或单个 FlateDecode 流，不接受嵌套蒙版。
  读取失败后仍可读取同一文档的其他对象。

## 调整灰度、RGB 和透明度

[底片校样](examples/negative.xl)用同一份样本画出原图和反相图。第二幅图传入含有 1 和 0 的 `PdfArray` 作为 `decode`，无需改写输入字节。

- `createSampledImage` 的 `decode` 每个颜色通道使用两个有限数值，分别对应原始值 0 和该位深的最大值。灰度用一对，RGB 按红、绿、蓝顺序用三对。可在提供透明度样本时用 `alphaDecode` 单独指定一对映射值。数组须由同一文档创建。
- `readImageRgba8` 支持直接或由对象引用指向的数值数组。按[PDF 参考手册的 Decode 数组规则](https://opensource.adobe.com/dc-acrobat-sdk-docs/pdfstandards/pdfreference1.6.pdf#page=337)对原始样本线性插值，再将结果限制到 0 至 1，换算为 0 至 255 的整数。两个端点相同时输出常量。`visitImageRows` 仍返回未映射的样本。
- 类型、长度或蒙版不匹配时抛出 `ValueError`，写入前会先检查两份数组。

## 写入和读回不同位深的图像

[灰阶校样](examples/gray_strip.xl)写入五个 16 位灰度样本，画出由黑到白的色块，再打开文档核对每个通道。运行 `xl run examples/gray_strip.xl`，默认写入 `gray-strip.pdf`。可以用 `XLANG_PDF_FIXTURE` 指定输出文件，成功时输出 `Gray levels 0 64 128 191 255`。

- `Document.createSampledImage(samples, width, height, components, depth, alpha=null, alphaDepth=8, interpolate=false, decode=null, alphaDecode=null)` 接收原始样本。`components` 为 1 或 3，分别表示灰度和按 RGB 顺序排列的颜色。位深是每个分量的位数，可选 1、2、4、8 或 16。
- 每行从一个新字节开始，先用高位，16 位值先写高字节。每行需要向上取整的 `width * components * depth / 8` 个字节。行尾未用的位在解码时忽略。提供 `alpha` 时，按单通道和 `alphaDepth` 单独计算行宽。输入均按完整行校验后再创建对象。
- 写入使用 Flate 压缩。`visitImageRows` 可以读回原始行。`readImageRgba8` 把灰度、颜色和蒙版的分量按各自范围转换成 0 至 255 的整数，默认映射下，16 位值除以 257 后四舍五入。该操作不做颜色管理。输入平面和最终输出各自不得超过 2147483647 字节。

## 写入和读回调色板图像

[库存热力图](examples/stock_heatmap.xl)将 32 个货架按库存分为缺货、低库存和充足三类，用 3 种颜色绘制带图例的 PDF。重新打开文件后逐像素核对颜色，统计结果分别为 4、6、22。可用 `XLANG_PDF_FIXTURE` 指定输出文件。

- `document.createIndexedImage(indices, width, height, rgb, interpolate = false, decode = null)` 接收按行排列的索引，每个像素输入一个字节。调色板是连续的 1 至 256 个 RGB 三元组，编号从 0 开始。输入尺寸、数量或编号出错时抛出 `ValueError`，不会创建图像对象。
- 写入时按调色板长度选择 1、2、4 或 8 位，从高位开始打包，每行末尾补零后用 Flate 压缩。`visitImageRows` 返回解压后的打包行，`readImageRgba8` 展开为 RGBA。
- 读取支持直接或间接引用的 `Indexed` 数组，基色为 `DeviceRGB` 或 `DeviceGray`。查找表可以是内嵌字节串或指向无过滤器或仅含 `FlateDecode` 的流的引用。解码后的表长必须与最大编号一致。绘图时的色彩管理不在此转换范围内。
- 多幅图使用相同颜色时，用 `document.createIndexedPalette(rgb)` 写入一个共享颜色表。每幅图调用 `document.createIndexedImageWithPalette(indices, width, height, palette, interpolate = false, decode = null)`。各图可以有不同的尺寸和 `Decode`。颜色表属于创建它的文档，传给另一个文档会抛出 `ValueError`，原文档关闭后不能继续写入。
- `document.createCompressedIndexedPalette(rgb)` 也能创建共享颜色表，适合颜色逐渐变化的色带。输入为 1 至 256 个 RGB 三元组。写入时按相邻颜色的各通道差值存成一行，使用 PNG Sub 预测与 Flate 压缩。短表可直接用 `createIndexedPalette`，避免额外流对象的开销。两种颜色表都由原文档持有。
- [充电站负载图](examples/load_band.xl)把 4 小时的 16 次读数和图例绑定到同一份压缩颜色表，重读后逐个核对 RGB。达到 12 kW 的时段共 3 个。
- 读取查找表时支持单个 Flate 过滤器及直接的 `DecodeParms` 字典。支持无预测、PNG 10 至 15 和每分量 8 位且每行至少两字节的 TIFF 2。行宽取决于表自己的 `Columns`、`Colors` 和 `BitsPerComponent`。有效行须完整覆盖表，最多 768 字节。其他 TIFF 布局、间接参数和过滤器数组不在支持范围内。参数或额外完整行错误抛出 `ValueError`，样本不足和解码诊断抛出 `RuntimeError`。与图像流一样，只能检查 [PDFio 1.6.6 解码器](https://github.com/michaelrsweet/pdfio/blob/v1.6.6/pdfio-stream.c) 返回的行和诊断。
- [座位预订变化](examples/seat_changes.xl)将早晚两个座位图并排写入 `seat_changes.pdf`。两张图共享一个颜色表。读回后对比 24 个座位，输出 `Seats booked 3 released 1`。
- [仓位容量图](examples/bin_capacity.xl)用相同的两位样本绘制已用和可用容量，第二行设 `Decode` 为 `[3 0]`。读回时核对六个仓位共余 8 格。
- 省略 `decode` 时，编号必须落在调色板内。传入同一文档创建的两个有限数值时，输入可覆盖整个位深。根据调色板数量选择 1、2、4 或 8 位，按两个端点线性映射后限制在调色板范围，再取最近的整数，半整数向上取整。例如三色表的两位编码 `0 1 2 3` 用 `[0 2]` 映射为 `0 1 1 2`。
- `readImageRgba8` 支持直接或间接的映射数组，灰度软遮罩按自己的映射单独转换。扫描行读取保留原始编码和行尾填充。

## 按扫描行检查图像

[灰度统计范例](examples/scan_rows.xl) 创建一页带图像的 PDF，重新打开后逐行统计亮度小于 128 的样本。默认输出每行 2、0、3 个暗像素，合计 5 个。可通过 `XLANG_PDF_FIXTURE` 指定临时文件路径。

`image.visitImageRows(maxRowBytes, visit)` 用 `imageRowBytes()` 决定每次的读取量，适用于未过滤或单个 FlateDecode 过滤器的 Image 对象。每次调用 `visit(index, data)` 时，`index` 从 0 开始，`data` 是一行可保留的 `bytes`。返回 `false` 提前停止。方法返回已交付的完整行数，包括触发停止的行。读完声明的高度后停止，不检查额外尾部数据。回调期间不能重新操作同一文档，抛出异常时仍会关闭读取流。

上限只限制单行字节数。保留行的数量由调用方控制。尺寸无效、行太宽、不支持的过滤器或非图像对象会抛出 `ValueError`。解码器报告错误或行不完整时抛出 `RuntimeError`。行内数据保留原样本布局，调色板索引、低位深打包样本和独立软遮罩需要按其各自的格式解释。JPEG 等编码可用 `openStream(false)` 读取原始数据。

`ReadStream.readChecked(count)`、`peekChecked(count)`、`consumeChecked(count)` 保留普通读取、预览和跳过的返回值。只要 PDFio 在本次操作中报告诊断就抛出异常。正常到达末尾时读取会返回空数据，无法跳过足够字节时返回 `false`。上游未报告的损坏仍需调用方根据数据格式检查。

## 检查页面内容流

范例 `examples/content_audit.xl` 逐页统计内容流里的文本显示指令数。
默认生成两页演示文件，也可以把 `XLANG_PDF_INPUT` 设为已有 PDF 路径进行只读检查。
遇到内联图片时，该流仅统计图片之前的指令，输出会标明结果不完整。
不递归进入表单对象，计数不能用来判断页面实际显示了多少字符。

`examples/inspect.xl` reads a page's media box and its decoded stream.
`test/object_graph.xl` creates a PDF with a cross-reference table and exercises
the graph, binary values and stream ownership.

## Writing objects and streams

Create arrays and dictionaries with `Document.createArray()` and
`createDictionary()`. They belong to the writer that created them. Insert
typed values with `append…` and `set…`. Name strings, text and keys are retained
by the native document. An empty binary string is written as an empty PDF string.
Direct containment accepts acyclic graphs within PDFio's nesting limit.
Indirect objects can refer to each other, including forward references.

Use `createObject()`, `createArrayObject()`, `createNameObject()`,
`createStringObject()` or `createNumberObject()` to create a numbered object.
Call `finish()` to write its current value or let `Document.close()` write
pending objects. Changes made to containers after their object is written
do not update its on-disk value.

Use `Document.createPage()` for a page's content stream and
`PdfObject.createStream()` for a stream object. `FILTER_NONE` writes bytes
as supplied. `FILTER_FLATE` compresses and supplies `/FlateDecode` when the
stream dictionary has no `/Filter`. `WriteStream.close()` finalizes the stream
and `Document.close()` finalizes an active stream before writing the trailer.
`examples/compose.xl` demonstrates page creation and indirect values.

## Native formatting

`VERSION`, `VERSION_MAJOR` and `VERSION_MINOR` identify the pinned PDFio
headers. See `examples/invoice.xl` for a complete formatted document.

| Scope | Methods available during the callback |
| --- | --- |
| `Document.withStrings(body)` | `StringFormatter.createString(value)` and `createStringf(format, …)` intern a value in the document. A null result signals allocation failure. Use `copy()` inside the callback to keep a language string. |
| `Dictionary.withFormat(body)` | `DictionaryFormatter.setStringf(key, format, …)` stores a formatted dictionary entry. The prepared backend retains both key and value. |
| `WriteStream.withFormat(body)` | `StreamFormatter.printf(format, …)`, `showTextf(unicode, format, …)` and `showTextOnNewLinef(wordSpacing, characterSpacing, unicode, format, …)` write to the open stream. |

The formatter and any returned native string expire when the callback
returns. Keep work on the same thread. During a callback, use its formatter
for all operations on that document. For dictionary and stream callbacks,
return the native boolean result. A false result raises a write error. A
failed stream write also prevents successful document finalization.

These are direct C variadic calls. **Use a trusted format string and match
every conversion to its exact C argument type.** Use `c_int` for `%d` and
each `*`, `c_uint` for `%X`, `c_longlong` for `%lld`, `c_double` for `%f`,
and a string for `%s`. An incorrect argument type or count can cause
undefined behavior. Pass external text as data to `%s` or use the ordinary
text methods. The language checks embedded NUL in text arguments. It does
not validate the C format against the arguments.

Only `StreamFormatter.printf` uses PDFio's stream formatter. It supports
`%H` for HTML/XML text, `%N` for a PDF name and `%S` for a PDF string.
Floating point output uses a period and trims trailing zeros. For this
formatter alone, a `%c` width above one expects a character buffer of at
least that many bytes. Use plain `%c` for one integer character. The other
four variadic methods use the platform's `vsnprintf`. The five functions
use 8192-byte buffers including the terminator. Output can truncate mid-text.
Use counted stream writes for longer or binary data.

Build PDFio with [the SDK preparation tool](../../../tools/prepare_pdfio_sdk.py).
The format patch retains temporary keys, handles long literal strings,
reads long long arguments at their native width and prevents recursive
formatter writes from I/O callbacks. The package staging tool runs the
native reference against the supplied library before accepting it.

To reproduce the comparison, run the three output examples and tests from
the creation section plus `examples/invoice.xl`, `test/format.xl` and
`test/format_errors.xl`, each with its own basename and `.pdf` extension.
Compile `test/format_native.c` with the prepared PDFio headers and library
and pass it the path to `format_native.pdf` in the same directory. Run
`python tools/check_pdf_output.py --format <directory>`. The check compares
decoded streams and fields so timestamps and document IDs can vary.

Use [the API checker](../../../tools/check_pdf_api.py) with a Clang catalog
of the two public headers, the matching native test receipt, the same CLI
and the staged package root. It checks signatures, constants, rectangle
layout, the matrix type, callbacks, native imports and generated call sites.
The output lists the candidate examples and tests containing each call site.
It cannot establish that a particular branch ran on that input.

## Copying pages and values

Pass a page from a reader to `writer.copyPage(page)` to append it to the
destination page tree. PDFio resolves inherited page attributes and remaps
indirect references. Repeating a page creates separate page entries that can
share content and resources. See `examples/merge.xl`.

`copyObject()` copies a reader's indirect object and its dependencies,
including stream data. It returns a reference to the finalized destination
object. Use `copyPage()` to add a page to the page tree. `copyArray()` and
`copyDictionary()` return editable destination containers. When copying
within a single writer, PDFio shares nested containers and indirect objects.
Across documents the source must be a reader, and can be closed after copying.
Close any active streams on both documents before copying. If a native copy
fails, discard the output file. Further writes and the first `close()` report
failure because some dependencies may already have been written.

Build PDFio with the [preparation tool](../../../tools/prepare_pdfio_sdk.py).
Its copy patch handles explicit PDF nulls and empty containers, preserves a
non-stream dictionary's numeric `/Length`, and checks allocation failures,
early end of input and errors while closing copied objects and streams.
`test/copy_native.c` uses the source files produced by `test/copying.xl` to
exercise individual allocation failures under GNU ld and sanitizers.

## Drawing and text

Use the page's `WriteStream` for paths, clipping, device and selected color
spaces, line styles, graphic state and transformations. `Matrix(a, b, c, d, e, f)`
uses PDF operand order. Marked content accepts an optional dictionary from the
same document. `drawImage()` draws an XObject registered with `Dictionary.addImage()`.

`Document.createBaseFont()` creates and finalizes a base font. Register it on the page with
`Dictionary.addFont()` before opening its content stream. `PdfObject.measureText()`
returns the text advance in points. Text operations include font selection,
position, spacing, scaling, rendering mode and `showJustified()`. The latter
pairs text fragments with PDF `TJ` offsets, expressed in thousandths of text
space. A null fragment applies its offset with no visible text.

`examples/draw.xl` draws a filled rectangle and centers text with a measured
base font. The drawing test checks the operators from a reopened PDF.

## Image and color resources

`Document.createImage()` accepts tightly packed, row-major 8-bit pixels with
one, three or four color components and an optional extra alpha byte per pixel.
Supply exactly `width * height * (components + alpha)` bytes. PDFio's predictor
accepts images up to 65,536 columns. `createImageFile()` uses PDFio's PNG and JPEG
readers. Register the resulting object with `Dictionary.addImage()` before
drawing it. The image object's width, height and decoded row byte count are
available through `imageWidth()`, `imageHeight()` and `imageRowBytes()`.

Create an indexed RGB palette with `createPaletteColorSpace()`. Use
`createStandardColorSpace()`, `createMatrixColorSpace()`,
`createPrimaryColorSpace()` or `createIccColorSpace()` for calibrated color.
The matrix helper takes nine values in row-major order and three white-point
coordinates, with an empty vector to omit either input. Register named spaces
with `Dictionary.addColorSpace()`, which returns false if PDFio declines a
duplicate name. `createIccProfile()` and `createIccProfileFile()` embed ICC data,
and `addOutputIntent()` associates a profile with the document's output intent.

`examples/image.xl` creates and draws a two-color indexed image from bytes.

## Embedded fonts

`Document.createFont()` embeds TrueType/OpenType data from `bytes`.
`createFontFile()` accepts the same formats from a file. Both default to
Unicode. Pass `false` to use PDFio's single-byte WinAnsi encoding. Register the
font with `Dictionary.addFont()` and use the same encoding when calling
`WriteStream.showText()`. Measure text on the created font before opening a
page stream.

The document owns one copy of each embedded memory font until PDFio releases
the font on document close. Windows non-ASCII file paths are read through xlang
and embedded from memory because the linked TrueType loader uses narrow paths.

`examples/embed_font.xl` uses the Open Sans fixture from the PDFio 1.6.6
distribution. To stage the font tests, pass that distribution's
`testfiles/OpenSans-Regular.ttf` and `testfiles/OpenSans-LICENSE.txt` as
`--resource` inputs to `tools/stage_service_extlib.py`.

## Document metadata and passwords

Read the author, creator, keywords, language, filename, producer, subject and
title through `Document`. Optional fields preserve the distinction between an
absent value and an empty string. `title()` keeps its historical empty-string
fallback. Use `titleValue()` for the optional title. Metadata setters require a
document opened for writing. `creationDate()` and `modificationDate()` use UTC
Unix seconds. A value of zero also represents an absent date in PDFio. Setters
accept dates from the Unix epoch through the platform's four-digit year range.

Call `setPermissions()` before creating any numbered objects or pages. Its
return value reports whether PDFio accepted the configuration. The locked
backend writes AES-128 and RC4-128. `ENCRYPTION_NONE` leaves the existing
configuration in place. Permission bits are passed through to PDFio unchanged.
The permission flags in an encrypted file are advisory downstream.

`openWithPassword()` supplies a single candidate. `openWithPasswordProvider()`
invokes a synchronous provider with the filename and a one-based request
number. Return a password string to continue or `null` to stop. PDFio tries
the blank password first and controls retries. Its supported encryption
handlers use the first 32 password bytes. The bridge's temporary native
password storage is cleared when the open call returns.

`examples/document_options.xl` creates a protected document and opens it with
the reader password. Build the backend from the pinned archive with the
[SDK preparation tool](../../../tools/prepare_pdfio_sdk.py) so encrypted
document dates and short metadata strings round-trip on PDFio 1.6.6.

For document information fields such as the title and author, the backend
writes non-ASCII text as UTF-16BE with a byte-order marker. Reading accepts
PDFDocEncoding, UTF-16 strings and PDF 2.0 UTF-8 strings with a byte-order
marker. The reader also accepts the unmarked UTF-8 written by older PDFio
1.6.6 builds when the producer identifies that version. This fallback
resolves otherwise ambiguous bytes in favor of UTF-8 for those files.
