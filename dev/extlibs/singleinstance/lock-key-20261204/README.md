# singleinstance 锁名跨平台收口

旧版在 Windows 上把不同名称 `aaa` 和 `aaG` 误认作同一把锁：
两者 Base64URL 文件名仅大小写不同。新版直接复用 XRT SHA-256 和
HEX 编码，生成固定 71 字符的小写文件名，Windows 和 Linux 使用同一规则。
不截断摘要；如果发生理论上的摘要碰撞，两个名称会争用同一把锁，
不会使同名互斥失效。原有 UTF-8 名称校验及 C/XLang 接口不变。

旧版和新版使用不同锁文件，部署前先停止仍使用旧版的实例。
不保留双文件查找或兼容写入，也不删除已有锁文件。

在旧包根目录执行以下命令检查并应用补丁，先核对回执中记录的源包、
补丁及候选归档哈希：

```text
git -c core.autocrlf=false -c core.whitespace=cr-at-eol apply --check --unidiff-zero /absolute/path/to/package.patch
git -c core.autocrlf=false -c core.whitespace=cr-at-eol apply --unidiff-zero /absolute/path/to/package.patch
```

Windows 复验覆盖原冲突、同名争用、128 字节名称、更深用户主目录、
独立模块、真实 C/XLang 双向进程争用和双语 JIT/AOT。默认 Windows 门禁
保留真实双 `XL_Context` 的 M8 失败。WSL 本轮未启动测试进程，Linux
仍需复跑；极深路径也仍受 XRT 文件 API 限制。不签收整包发布级。
实际证据见 `dev/release-materials/provenance/extlib-singleinstance-lock-key-20261204.json`。

后续 WSL 恢复后，用相同包字节补跑 Linux 完整门禁，44/45 项符合，
唯一不符仍为真实双 `XL_Context` 的 M8。C/XLang 双向争用和独立
SHA-256 文件名对照通过；见[Linux 验收回执](../../../release-materials/provenance/extlib-singleinstance-lock-key-linux-20261204.json)。
