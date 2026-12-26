# icu 2.0.0

使用 ICU 77.1 处理 Unicode 文本和区域格式。Windows x64 候选附带版本化 ICU 动态库、数据和许可证。使用者需要安装匹配的 Microsoft Visual C++ x64 运行库。

```xl
import icu

println(icu.normalize("Café"))
for piece in icu.segments("中👩‍💻é")
    println(f"{piece.start} {piece.stop} {piece.text}")
end
auto order = icu.Collator("zh-CN", numeric = true)
println(order.compare("文件2", "文件10"))
order.close()
println(icu.formatNumber(1234.5, "de-DE"))
println(icu.formatDateTime(0, zone = "Asia/Shanghai"))
```

## 文本变换和分段

- `version()` 返回当前 ICU 版本。`normalize(text, form = "NFC")` 支持 NFC、NFD、NFKC、NFKD 和 NFKC_CF。`upper(text, locale)`、`lower(text, locale)` 按区域转换大小写，默认使用 und。`foldCase(text)` 做 Unicode 默认大小写折叠。文本参数可含零字节。
- `scriptOf(cp)` 返回 Unicode 标量对应的短脚本标记，例如 Hani、Latn。保留 1.0 的 8 个辅助函数及编号表。`utf8Len` 现在会拒绝代理码点和越界值。
- `segments(text, kind = "grapheme", locale = "und")` 接受 grapheme、character、word、line、sentence。前两项均指扩展字素簇。结果为 `Segment` 数组，`text` 为原文片段，`start` 和 `stop` 是从零起算的 UTF-8 字节区间，包含起点、不包含终点。保留空格和标点。`status` 为 ICU 规则状态，word 模式下小于 100 通常表示非词片段。
- `visualRuns(paragraph, baseDirection = "auto")` 返回视觉顺序的双向文本段，接受 auto、ltr、rtl。每段保留逻辑顺序的原文，`direction` 为 ltr 或 rtl，`status` 为嵌入级别。一次传入一个段落。换行、按脚本和字体进一步切分由调用方完成。
- 与 harfbuzz 联用时，把段落中的文本段按 `direction` 交给字体排版，并将段起点加到每个字形的 `cluster` 上，得到对应的原文字节位置。若另行拆分，还需累加子段起点。示例见 `integration/layout.xl`，该联测额外使用 HarfBuzz 候选及测试字体。

## 排序与格式化

- 区域参数接受 BCP 47 标签或用下划线分隔的常用写法。语法错误会被拒绝。语法正确但缺少专用数据时可能回退到父区域或根区域。
- `Collator(locale = "und", strength = "tertiary", numeric = false)` 支持 primary、secondary、tertiary、quaternary 和 identical。`compare(left, right)` 返回 -1、0 或 1。`sortKey(text)` 返回可按字节比较的排序键。只比较同版本、同配置生成的键。用完调用 `close()`，可重复关闭。
- `formatNumber(value, locale = "en-US", style = "decimal", currency = "")` 格式化有限浮点数。`formatInteger` 使用相同选项，保留 64 位整数精度。支持 decimal、currency、percent、scientific、spellout、ordinal、compact。currency 样式下可指定三字母货币代码，例如 USD。规则和文本取决于 ICU 区域数据。
- `formatDateTime(unixMillis, pattern = "yyyy-MM-dd HH:mm:ss", locale = "en-US", zone = "UTC")` 接受 Unix 毫秒、ICU 日期模式和系统时区 ID。用 UTC、Asia/Shanghai、America/New_York 等时区名。日期模式区分大小写，月份用 MM，分钟用 mm。

## 构建与验证

仓库根目录运行。需要 Python 3.12、带完整 Intl 的 Node.js、支持 C++17 的 g++，Windows 使用 MinGW-w64。Linux 构建还需 ICU 77.1 开发包和 pkg-config，尚待实机验证。

```text
python -B tools/check_icu_extlib.py --work D:/xlang-dev-materials/core-extlibs --fetch --verify-rebuild
```

可追加 `--harfbuzz-report` 和同平台的 HarfBuzz 验证记录路径启用联测。需要记录中引用的本地候选归档。脚本校验归档和测试字体摘要，使用外部目录进行验证。Node.js Intl 对照字素、词和句子边界、区域大小写、排序、数字及日期。Python unicodedata 和 casefold 对照正规化与大小写折叠。

将 `XLANG_PACKAGE_PATH` 指向解包的 extlibs 后可运行 `xl run lib/bindings/icu/examples/locales.xl`。Windows AOT 部署时请一并复制 native 目录中的四个动态库和包内 LICENSE。
