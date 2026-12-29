# pptx 2.2.0

以纯 xlang 源码生成 PowerPoint 的 .pptx 文档。使用运行目录的 `zip` 扩展和它的 `_libzip`、`_zlib` 依赖，不需要在写入端安装 PowerPoint。文本、表格、形状和 PNG 图片分别作为可编辑的幻灯片对象保存。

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

## 演讲者备注

[交接会范例](examples/briefing.xl)在第一页和第三页写入备注，第二页只展示明细表。

```xl
sheet.setNotes("先核对产地与采收日期。\n\n请分拣员确认两个批次。")
assert sheet.notes().contains("采收日期")
sheet.setNotes("")  // 删除这一页的备注
```

- `Slide.setNotes(text)` 替换当前页的纯文本备注。换行符 CR、LF、CRLF 均分段。`notes()` 返回用 LF 分隔的文本，无备注时返回空字符串。要追加内容，可拼接原文本后再次调用。
- 每页备注最多 1 MiB、1000 段，包括空段。传入非法 XML 字符、段落过多或写入后超过页面预算会抛出 `ValueError`，原备注保持不变。
- 备注存放在独立的 PowerPoint 备注页中，可继续编辑，所有备注页共享带幻灯片缩略图和正文占位符的母版。清空全部备注后再次编码，不生成备注页和备注母版。备注随文件一起分发，分享前请检查内容。长备注的打印分页由阅读器处理。

## 可编辑表格

[分拣记录范例](examples/table.xl)使用两个原生表格分别保存明细和汇总。在 PowerPoint 中可以逐格编辑文字、插入行列或调整列宽。

```xl
array<array<string>> rows = [["产地", "鲜叶（公斤）"], ["北坡", "120"], ["溪畔", "85"]]
sheet.addTable(rows, 60, 168, 840, 216, [520, 320], ["left", "right"], size=20)
```

`addTable(rows, x, y, width, height, columnWidths=null, align=null, header=true, size=16, headerColor="205147", font="Microsoft YaHei")` 以磅为单位创建表格，按行填入字符串。数字格式由调用者确定。每个表格计作一个幻灯片对象。

- 行列必须为非空矩形，最多 1000 行、100 列、10000 个单元格。允许空白单元格和换行。写入失败时页面不保留半张表格。
- 默认等分列宽；指定列宽时每列为正整数，宽度之和必须等于表宽。行高均分，细小余量按 Office 内部长度单位分配到前几行或列。
- `align` 为逐列对齐方式，默认左对齐。可选 left、center、right。默认首行为白色加粗标题，其余行交替使用白色和浅绿色。汇总行不需要标题时传 `header=false`。
- 暂不支持合并单元格、自动分页或按文字测量行高。调用者需为多行文字保留足够空间。

## API

- `Presentation(width=960, height=540)` 的页面宽高、对象位置和大小均为整数磅，每英寸 72 磅，坐标原点在页面左上角。宽高各支持 72 到 4032 磅。默认宽高比为 16 比 9。
- `addSlide(background="FFFFFF")` 追加一页并返回 `Slide`。`count()` 返回页数。颜色以六位十六进制 RGB 传入，省略井号。
- `addText(text, x, y, width, height, size=24, color="182835", bold=false, align="left", font="Microsoft YaHei")` 创建文本框。CR、LF、CRLF 均分段，文本作为普通字符串传入，自动转义 XML 特殊字符。字号为 1 到 400 磅，对齐可选 left、center、right。阅读器负责字形排布。库检查对象边界，无法预测字体替换造成的换行和溢出。
- `addShape(kind, x, y, width, height, color)` 使用预设几何。支持 rect、roundRect、ellipse、triangle、diamond、pentagon、hexagon、rightArrow、star5、cloud。
- `addPNG(image, x, y, width, height, description="")` 接受 PNG 字节，可通过 `file.readBytes` 加载。图片按给定矩形显示，保持比例需要调用方选择对应的宽高。包只检查头尾标记和长度，不解码像素或校验所有数据块。单张图片上限 8 MiB。用 `pictureCount()` 和从 0 开始的 `picture(index)` 读取嵌入数据。
- 对象按添加顺序叠放。每页最多 10000 个对象，形状 XML、图片和备注页 XML 共计不超过 32 MiB。文档最多 1000 页，累计对象内容上限 128 MiB。在内存中构造 ZIP，需要额外的工作内存。
- `encode()` 返回完整文档字节。`save(path, overwrite=false)` 默认在发现同名文件时拒绝写入，传 `overwrite=true` 显式替换。先完成编码再使用 `file.writeBytesAtomic` 保存。存在性检查与写入分开进行，并发写同一路径时由调用方协调。
- 原有 8 个辅助函数保留。`emuToCm` 按旧约定返回整数毫米，360000 EMU 对应 10。过渡、动画、图表等名称映射只作兼容，目前不写入这些效果。

## 独立验证

仓库根目录运行以下命令，需 Python 3.12 以上、python-pptx 和 lxml。工作目录位于仓库外。

```powershell
python -B tools/core_package_store.py --store D:/xlang-dev-materials/core-extlibs/packages --check pptx --fetch
```

验证器校验 [ECMA-376 第四部分](https://ecma-international.org/publications-and-standards/standards/ecma-376/) 的 SHA-256，读取 Transitional XML 架构。可用 `--input` 指定已缓存的 `ECMA-376-4_5th_edition_december_2016.zip` 完整路径来替代 `--fetch`。检查 JIT 和 AOT 输出的 ZIP 完整性、部件关系、主文档、母版、布局、主题和每一页的 XML。使用 python-pptx 独立核对页序、文本、字体样式、几何及原始图片字节。表格检查还会读取单元格、列宽、行高和样式，修改一格后重新保存并读回。备注检查覆盖横竖版页面、跨页引用、编辑保存、清除和图片共存。验证结束自动清除临时目录，只保留候选归档和小型记录。[PresentationML 结构说明](https://learn.microsoft.com/en-us/office/open-xml/presentation/structure-of-a-presentationml-document) 描述了各个部件的关系。此验证不覆盖特定桌面阅读器的渲染效果。
