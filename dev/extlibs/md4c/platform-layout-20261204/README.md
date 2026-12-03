# MD4C 发布目录验收

修正平台发布目录下的测试夹具和 C/XLang 范例路径。分配门禁分别验证三种
语言渲染入口都有故障点且能重试成功。保留原 CRT 注入、UTF-8、超限和 ABI
检查，不修改渲染器、随包解析器或公开声明。

`package.patch` 相对 `release/win_x64/extlibs/md4c`，`example.patch`
相对 `release/win_x64/examples/extlibs/data_format`。先执行
`git apply --check --unidiff-zero --directory=<对应目录> <补丁>`。
源码、双平台门禁及详情页候选见[交付记录](../../../release-materials/provenance/md4c-platform-layout-20261204.json)。
