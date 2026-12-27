# pdfium 2.0.0

使用 [PDFium 162.0.8230.0](https://github.com/bblanchon/pdfium-binaries/releases/tag/chromium/8230) 读取 PDF，提取文字和渲染页面。Windows x64 包包含 PDFium 动态库、配套许可和 xlang 接口。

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

## 接口

- `load(filename, password="")` 读取文件，`Document(data, password="")` 从 bytes 打开文档。文档持有内容副本，限制为 256 MiB。需要口令的文档由调用方提供口令。无法解析、口令不匹配或没有页面时抛出 `ValueError`。
- `pageCount()` 返回总页数。页码从 0 开始。`width(page)` 和 `height(page)` 的单位为点，72 点对应 1 英寸。
- `text(page)` 提取原有文字层，保留 PDFium 判断的空白和换行。空页返回空字符串。字体没有 Unicode 映射时可能产生替代字符。扫描图片需要另行做 OCR。
- `render(page, dpi=96, annotations=true, grayscale=false)` 返回独立的 `Bitmap`。分辨率范围为 1 到 2400 DPI，尺寸向上取整，单边最多 16384 像素，总计最多 16777216 像素。注释使用 PDFium 的 `FPDF_ANNOT` 标志，未实现交互式表单环境。
- `Bitmap.width()` 和 `height()` 返回像素尺寸。`bgra()` 为白底、从上到下的连续 BGRA 数据，每行占宽度乘 4 字节。`bmp()` 返回完整 32 位 BMP 文件字节，`save(filename)` 原子写入 BMP。
- 文档及位图都可重复 `close()`，关闭后再访问会抛出 `RuntimeError`。文档关闭不影响已渲染的位图。原生层对 PDFium 调用加锁，同一对象应串行使用，避免在操作过程中从其他线程关闭对象。
- 保留原六个名称查询接口和 `dpiScaleX1000`。名称表沿用 1.0 的编号。当前仅支持 Windows x64，尚未提供编辑、保存修改后的 PDF 或交互表单功能。

## 复验

从仓库根目录运行。构建需要 Python 3.12 以上和 MinGW G++。测试使用 ReportLab、pypdf 及其 AES 依赖、Pillow、Poppler 的 `pdftoppm` 和支持中文的 TrueType 字体。默认使用系统的 `Deng.ttf`，可通过 `--font` 指定其他兼容字体。

```powershell
python -B tools/check_pdfium_extlib.py --work D:/xlang-dev-materials/core-extlibs --fetch --verify-rebuild
```

验证器核对 SDK 的 SHA-256，独立构建两个归档。在解包目录运行静态检查、JIT 和 AOT。核对中文文本、空白页、口令文档、非法页码和超限尺寸。用 Poppler 对照彩色和灰度像素，用 Pillow 解码 BMP 并检查原始字节和行方向。测试 PDF 和字体留在开发环境。

试用时将 `XLANG_PACKAGE_PATH` 指向对应批次的 `unpacked/extlibs`。AOT 部署需要将 `pdfium/native` 的两个 DLL 同时放在程序旁，运行时无需 Python 或 Poppler。
