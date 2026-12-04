# pinyin ASCII 按段转写

`package.patch` 相对 `release/<平台>/extlibs/pinyin`，`example.patch` 相对
`release/<平台>/examples/extlibs/data_format`。两份补丁均使用
`git apply --check --unidiff-zero` 验证。字表、公开 ABI 及输出合同不变。

`compare_ascii.c` 与修复前后的 `pinyin_native.c` 分别编译，再链接同一份
`test/xrt_runtime.c`。两个转写对象都宏重命名 `xrtBufferAppend` 和
`xrtUtf8Decode` 为 `counted_append` 和 `counted_decode`；旧对象额外将
`xpinyin_convert_n`/`xpinyin_initials_n` 改名 `old_convert`/`old_initials`，
两个非计长入口加 `old_` 前缀，避免链接冲突。计数限定转写函数直接调用，
不作为端到端时延基准。

归档、旧范例复现及双平台门禁见[交付记录](../../../release-materials/provenance/pinyin-ascii-runs-20261204.json)。
