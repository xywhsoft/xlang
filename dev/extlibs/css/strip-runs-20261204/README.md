# CSS 去注释分段复制

正文按原样成段追加；注释仍替换为一个空格，保留引号中的文本和转义。
固定 1 MiB 前缀夹具由 1,048,580 次正文追加降为两次，输出字节一致。
这是 XRT 追加调用数，不是耗时比。公开语义、ABI 与 IDE 命令不变。

`package.patch` 相对 `release/win_x64/extlibs/css`，`example.patch`
相对 `release/win_x64/examples/extlibs/data_format`。先用
`git apply --check --unidiff-zero --directory=<对应目录> <补丁>` 检查。
源码归档、双平台门禁、离线官网候选和发布目录复跑在[交付记录](../../../release-materials/provenance/css-strip-runs-20261204.json)。
