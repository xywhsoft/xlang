# pptx 2.0.0

以纯 xlang 源码生成 PowerPoint 的 .pptx 文档。使用运行目录的 `zip` 扩展和它的 `_libzip`、`_zlib` 依赖，不需要在写入端安装 PowerPoint。文本、形状和 PNG 图片分别作为可编辑的幻灯片对象保存。

## 从一页开始

```xl
import pptx

func main(...) as int
    auto deck = pptx.Presentation()
    auto sheet = deck.addSlide("F3F7F5")
    sheet.addText("秋茶采收记录", 60, 58, 840, 68, 40, "125342", true)
    sheet.addText("北坡茶园", 62, 224, 800, 46, 26)
    sheet.addText("十月共采收 120 公斤鲜叶", 62, 288, 800, 60, 30)
    deck.save("采收记录.pptx")
    return 0
end
```

[可运行范例](examples/harvest.xl) 从第一个命令行参数读取输出路径。[多页用例](test/roundtrip.xl) 展示文本换行、形状、图片和再次保存。

## API

- `Presentation(width=960, height=540)` 的页面宽高、对象位置和大小均为整数磅，每英寸 72 磅，坐标原点在页面左上角。宽高各支持 72 到 4032 磅。默认宽高比为 16 比 9。
- `addSlide(background="FFFFFF")` 追加一页并返回 `Slide`。`count()` 返回页数。颜色以六位十六进制 RGB 传入，省略井号。
- `addText(text, x, y, width, height, size=24, color="182835", bold=false, align="left", font="Microsoft YaHei")` 创建文本框。CR、LF、CRLF 均分段，文本作为普通字符串传入，自动转义 XML 特殊字符。字号为 1 到 400 磅，对齐可选 left、center、right。阅读器负责字形排布。库检查对象边界，无法预测字体替换造成的换行和溢出。
- `addShape(kind, x, y, width, height, color)` 使用预设几何。支持 rect、roundRect、ellipse、triangle、diamond、pentagon、hexagon、rightArrow、star5、cloud。
- `addPNG(image, x, y, width, height, description="")` 接受 PNG 字节，可通过 `file.readBytes` 加载。图片按给定矩形显示，保持比例需要调用方选择对应的宽高。包只检查头尾标记和长度，不解码像素或校验所有数据块。单张图片上限 8 MiB。用 `pictureCount()` 和从 0 开始的 `picture(index)` 读取嵌入数据。
- 对象按添加顺序叠放。每页最多 10000 个对象，形状 XML 和图片共计不超过 32 MiB。文档最多 1000 页，累计对象内容上限 128 MiB。在内存中构造 ZIP，需要额外的工作内存。
- `encode()` 返回完整文档字节。`save(path, overwrite=false)` 默认在发现同名文件时拒绝写入，传 `overwrite=true` 显式替换。先完成编码再使用 `file.writeBytesAtomic` 保存。存在性检查与写入分开进行，并发写同一路径时由调用方协调。
- 原有 8 个辅助函数保留。`emuToCm` 按旧约定返回整数毫米，360000 EMU 对应 10。过渡、动画、图表等名称映射只作兼容，目前不写入这些效果。

## 独立验证

仓库根目录运行以下命令，需 Python 3.12 以上、python-pptx 和 lxml。工作目录位于仓库外。

```powershell
python -B tools/check_pptx_extlib.py --work D:/xlang-dev-materials/core-extlibs --fetch --verify-rebuild
```

验证器校验 [ECMA-376 第四部分](https://ecma-international.org/publications-and-standards/standards/ecma-376/) 的 SHA-256，读取 Transitional XML 架构，缓存后可省略 `--fetch`。检查 JIT 和 AOT 输出的 ZIP 完整性、部件关系、主文档、母版、布局、主题和每一页的 XML。使用 python-pptx 独立核对页序、文本、字体样式、几何及原始图片字节。[PresentationML 结构说明](https://learn.microsoft.com/en-us/office/open-xml/presentation/structure-of-a-presentationml-document) 描述了各个部件的关系。此验证不覆盖特定桌面阅读器的渲染效果。
