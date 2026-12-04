# INI 多行值扩容

续行按累计字节数检查限额，再用 XRT 字符串缓冲扩展条目现有分配。不扫描或复制逐步增长的值前缀。每次提交完整一行，超限或扩容失败保留已读的完整行和原诊断位置。单行值仍按原长度保存；多行值保留扩容余量，不额外复制正文做缩容。

`test/test_ini.c` 固定 4,096 行输入，核对全部字节、精确限额、超限位置与已解析前缀，再枚举短输入实际发生的分配失败。双语 `profiles` 范例展示混合行尾和缩进的规范化写回。

`package.patch` 相对 `release/<平台>/extlibs/ini`，在匹配基线的包目录运行 `git -c core.autocrlf=false apply --check --unidiff-zero <补丁绝对路径>`，然后移除 `--check` 应用。公开 API、C ABI 和包清单均不变。历史 GCC/WSL 风险不因本轮通过关闭。详见[验收收据](../../../release-materials/provenance/ini-multiline-growth-20261204.json)。
