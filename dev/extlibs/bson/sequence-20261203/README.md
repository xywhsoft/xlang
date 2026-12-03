# BSON 序列借用编码

`package.patch` 相对于平台运行目录，基于此前已安装的 Linux
顺序文档编码包。在副本中运行
`git -c core.autocrlf=false -c core.whitespace=cr-at-eol apply --check --unidiff-zero <patch>`，
然后去掉 `--check` 应用。Windows 原包还没有此前的顺序文档补丁，
不应将本补丁直接叠到原 Windows 包。

[交付收据](../../../release-materials/provenance/bson-sequence-runtime-20261203.json)
记录归档与对应哈希。归档含完整包、双语例与回归，不含运行时和
编译器。Linux 已部署；Windows 候选仅归档，原 RFS 门禁保留失败。
