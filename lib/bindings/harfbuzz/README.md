# harfbuzz 2.0.0

使用 HarfBuzz 12.3.2 的 OpenType 排版功能。传入字体和一段方向、文字系统、语言一致的文本，取得按绘制顺序排列的字形、原文位置、推进量和偏移。可用于计算行宽或把位置信息交给字体渲染器。

```xl
import harfbuzz

auto font = harfbuzz.Font("Roboto-Regular.ttf")
auto run = font.shape("office AV", language = "en", features = "liga=1,kern=1")
int penX = 0
int penY = 0
for glyph in run.glyphs
    int x = penX + glyph.xOffset
    int y = penY + glyph.yOffset
    println(f"{glyph.id} {glyph.cluster} {x} {y}")
    penX = penX + glyph.xAdvance
    penY = penY + glyph.yAdvance
end
font.close()
```

## 字体和单位

- `Font(filename, index = 0)` 和 `Font(data, index = 0)` 分别接受文件名与字体字节。字体集合下标从零开始。`faceCount()`、`glyphCount()`、`unitsPerEm()`、`axisCount()` 返回集合面数、字形数、每 em 设计单位和可变轴数量。无效文件或集合下标会被拒绝。
- `nominalGlyph(codepoint)` 查询 Unicode 标量的基本字形，返回 0 表示缺字。连字替换、上下文形式和组合字符定位需使用 `shape`。`extents(id)` 查询当前缩放下的字形边界，返回 `xBearing`、`yBearing`、`width`、`height`，无边界信息时返回 `null`。常规坐标系 Y 轴向上，高度可能为负。
- 默认使用字体设计单位。`setScale(x, y = 0)` 设置每 em 的水平和垂直单位数，y 省略时与 x 相同。例如 16 像素字号可用 `setScale(1024)`，再把结果除以 64 换算成像素。以 `setScale(font.unitsPerEm())` 恢复默认值。
- `setVariations("wght=700")` 设置可变字体的设计轴，多个轴用逗号分隔。会检查轴是否存在、取值范围和重复设置。传空字符串恢复默认。修改失败会保留之前的设置。

## 排版结果

`shape(text, direction = "", script = "", language = "und", features = "")` 可指定 ltr、rtl、ttb、btt 四种方向，以及 Latn、Arab、Hani 等四字母脚本标记。省略方向或脚本时由 HarfBuzz 推断。语言使用 en、ar、zh-Hans 等标签。OpenType 特性使用 HarfBuzz 表达式，例如 `liga=0,kern=0` 或 `liga[0:6]=0`。

- `Run.direction`、`script`、`language` 表示实际采用的属性。`xAdvance`、`yAdvance` 为位移总量。字形位置先叠加偏移，绘制后再移动笔尖。
- `Glyph.cluster` 和特性范围均采用 UTF-8 字节下标。多个字形可能指向同一原文位置，一个字形也可能由多个字符合成。右到左的结果可能按下标递减。`unsafeToBreak()` 为真时，在该处断开需要重新排版。此标志不负责语言层面的断行判断。
- 同一字体对象复用原生缓冲区，请串行调用。返回的字形数据由 xlang 持有，后续排版或 `close()` 不会使旧结果失效。空文本返回零个字形。原有方向、脚本、特性名称和非负数值求和接口保留，`detectDir` 使用 HarfBuzz 推断方向。
- 混排段落应先按方向、脚本及可用字体切分，再逐段排版。段落双向重排、字体回退选择、自动换行与光栅化由调用方处理。

## 验证

需要 Python 3.12、支持 C++17 的 g++，Windows 使用 MinGW-w64。Linux 还需同版本的 hb-shape，尚待实机验证。

```text
python -B tools/check_harfbuzz_extlib.py --work D:/xlang-dev-materials/core-extlibs --fetch --verify-rebuild
```

上游源码和 Windows 验证工具按 SHA-256 校验。源码包自带的测试字体只在外部验证目录使用，候选包含封装动态库及 COPYING、COPYING.ms-use。验证器逐字形对照 hb-shape，覆盖连字和字距开关、特性范围、组合附标、阿拉伯语、日文横竖排、非均匀缩放、可变字重。另测字体集合和错误恢复。重复构建复用已校验的 HarfBuzz 对象文件。

解包后将 `XLANG_PACKAGE_PATH` 指向解包的 extlibs，可运行 `xl run lib/bindings/harfbuzz/examples/shape.xl -- font.ttf`。部署 AOT 程序时需带上 native 目录中的动态库和应用自行选择的字体。
