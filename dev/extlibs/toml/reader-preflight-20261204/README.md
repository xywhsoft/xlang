# TOML Reader 计长首因

缺少 Size/Tell 能力或查询报告 `UNSUPPORTED` 时，继续使用 XRT 的有界读取。实际查询失败立即返回 `IO` 或 `MEMORY`，不读取正文，保留底层 XRT 错误。接管关闭成功或失败均不能覆盖它。已知剩余长度预检沿用当前游标和 `tomlc17` 的长度硬上限。

C 回归覆盖计长失败、能力缺失、精确剩余长度、EOF 之后与长度硬上限，每组组合借用/接管、关闭成功/IO/OOM、有/无错误输出参数。双语 `output_limit` 范例同时验证带中文的精确 UTF-8 输入限额和原输出限额。

在与验收收据基线一致的 `release/<平台>/extlibs/toml` 下运行 `git -c core.autocrlf=false -c core.whitespace=cr-at-eol apply --check --unidiff-zero <补丁绝对路径>`，通过后移除 `--check` 应用。公开 API/ABI、依赖与第三方源码不变，保留 [M1 原正例](../../../extlib_blockers/toml_dict_var_projection.md)。[验收收据](../../../release-materials/provenance/toml-reader-preflight-20261204.json)。
