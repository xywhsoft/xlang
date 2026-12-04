# slugify 日文与韩文保留规则

`package.patch` 相对 `release/<平台>/extlibs/slugify`，`example.patch` 相对
`release/<平台>/examples/extlibs/data_format`。两份补丁均使用
`git apply --check --unidiff-zero` 检查；公开接口、所有权和输入限制不变。

`compare_cjk.c` 独立读取官方 [Unicode 17.0 Scripts](https://www.unicode.org/Public/17.0.0/ucd/Scripts.txt)
数据。编译同一份 `test/xrt_runtime.c`，旧 `slugify_native.c` 额外定义
`xsl_slugify=old_slugify`、`xsl_is_ascii=old_is_ascii`，与新实现和对照程序一同
链接。以数据文件作为对照程序唯一参数。先验数据 SHA-256 为
`9f5e50d3abaee7d6ce09480f325c706f485ae3240912527e651954d2d6b035bf`。
选定字符必须保留原字节，其余按旧实现同一输入对照。不将 Unicode 数据打包。

复现、归档和双平台验收见[交付记录](../../../release-materials/provenance/slugify-cjk-coverage-20261204.json)。
