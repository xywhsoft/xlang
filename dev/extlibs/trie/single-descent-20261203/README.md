# Trie 单次路径查找

`package.patch` 路径相对于平台运行目录。在已交付旧版的副本中，用
`git -c core.autocrlf=false apply --check --unidiff-zero <patch>` 检查，
随后去掉 `--check` 应用。该补丁包含包源码、测试、文档和中央双语
范例，不包含语言编译器、IDE、XRT 或其他包。

[交付收据](../../../release-materials/provenance/trie-single-descent-runtime-20261203.json)
列出原始门禁、计数夹具和源码归档的哈希；发布目录本身不跟踪。Windows
已同步。Linux 隔离验证通过 C sanitizer、普通程序和局部对照，但顶层
AOT 仍有主线 M2，未安装为正式包。
