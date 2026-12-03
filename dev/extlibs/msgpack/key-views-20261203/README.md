# MessagePack 借用字典键

`package.patch` 路径相对于平台运行目录。用旧版发布目录的副本执行
`git -c core.autocrlf=false -c core.whitespace=cr-at-eol apply --check --unidiff-zero <patch>`，
检查后去掉 `--check` 应用。归档只包含此包的实现、测试、范例和
文档，不替换编译器、XRT 或 IDE 目录。

[交付收据](../../../release-materials/provenance/msgpack-key-views-runtime-20261203.json)
记录原始门禁、性能夹具和源码归档的哈希；Windows 与 Linux 均更新
现有包。全局 IDE 目录与编译器绑定仍须主线处理。
