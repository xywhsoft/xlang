# INI 解析视图

解析器将已校验的计长视图传给模型，不再构造一次性节名、键、值和注释字符串。
模型拥有保存后的数据，空注释不分配。覆盖旧键、续行以及公开 `set` 的校验
语义不变。解码和字符串复制仍使用现成的 XRT API。

`package.patch` 相对 `release/<平台>/extlibs/ini`，可用
`git apply --check --unidiff-zero --directory=<包目录> <补丁>` 复验。
固定分配夹具、双语范例及两端交付记录见[验收收据](../../../release-materials/provenance/ini-parser-views-20261204.json)。
