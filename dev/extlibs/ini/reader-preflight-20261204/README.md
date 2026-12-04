# INI Reader 计长首因

非零输入限额才在可用时预检 Reader 剩余字节。无 Size 能力、缺少 Tell 或返回 UNSUPPORTED 时，按原限额有界读取。实际 Size/Tell 故障不调用正文；公开 INI 错误为 IO 或 MEMORY，XRT 保留原错误对象和完整消息。已知超限仍直接拒绝，定位在 EOF 之后仍按 EOF 处理。

固定 C 流夹具在旧包复现六个计长故障被忽略；新包另验六种失败的原始错误类型、域、码、完整消息、借用/接管关闭和内存恢复，保留原 14 个流关闭测试与 C/XLang 范例。

在与验收收据基线逐文件哈希一致的 `release/<平台>/extlibs/ini` 目录，运行 `git -c core.autocrlf=false apply --check --unidiff-zero <补丁绝对路径>`，通过后移除 `--check` 应用。公开签名、ABI、依赖和包清单不变。历史工具链风险不因本轮通过而关闭。详见[验收收据](../../../release-materials/provenance/ini-reader-preflight-20261204.json)。
