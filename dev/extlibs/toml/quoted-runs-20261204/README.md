# TOML 引号文本按连续片段写出

`package.patch` 以 TOML 包目录为根，`central-example.patch` 以对应平台的发布目录为根；两份补丁均使用 `git apply --unidiff-zero`。先以 `git -c core.autocrlf=false -c core.whitespace=cr-at-eol apply --check --unidiff-zero` 核对基线，再应用。

写出器共享键和值的 UTF-8 与长度校验，按连续片段追加普通字节，并分别保留键和值的既有转义。补丁同时更新配额恢复的 C/XLang 范例、离线详情页和按平台查找资源的默认测试入口。中央 C 范例的补丁只修正相对包含路径。

原生 API、XLang 声明、依赖清单和第三方源码均不变。字典投影的 [M1 阻断](../../../extlib_blockers/toml_dict_var_projection.md) 不在该补丁内；完整门禁仍保留原字典正例。证据和已验证归档见[验收记录](../../../release-materials/provenance/toml-quoted-runs-20261204.json)。
