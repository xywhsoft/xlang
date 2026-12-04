# netrc 输入计长首因

输入限额非零时，Reader 的总量和游标用于读取前的剩余字节检查。无查询能力或报告 `UNSUPPORTED` 时仍使用 XRT 有界读取；实际 Size/Tell 故障不读正文，保留原 XRT 错误对象，包级错误分为 `IO` 和 `MEMORY`。接管关闭失败不会替换已记录的首因。不限输入时不查询元数据。

固定 C 夹具将计长故障与关闭失败组合，覆盖借用/接管、无对应能力、已知超限、未知超限的待取回字节、当前位置和 EOF 之后。双语 `escaped_credentials` 只打印验证结果，使用合成数据检查 UTF-8 字节限额差一字节时拒绝和正好命中时重试。

在匹配基线的 `release/<平台>/extlibs/netrc` 中，用 `git -c core.autocrlf=false -c core.whitespace=cr-at-eol apply --check --unidiff-zero <补丁绝对路径>` 核对，再移除 `--check` 应用。未更改公开签名、ABI 或依赖，不绕行 [M1 字典投影](../../../extlib_blockers/netrc_language_document_write.md)。[验收收据](../../../release-materials/provenance/netrc-reader-preflight-20261204.json)。
