# semver 发布目录验收

两平台门禁各自使用对应平台的 SDK、编译器、包和范例。新纳入的公共范例
必须完整结束，并在 JIT/AOT 输出一致。保留包内三组双语范例、内存与
所有权检查、独立元数据参照和可选的固定版本 Node.js 对照。实现和 ABI 不变。
独立 C 夹具只启用内存故障注入和计数，不再构建无关的 XRT 模块。

`package.patch` 相对 `release/<平台>/extlibs/semver`，可用
`git apply --check --unidiff-zero --directory=<包目录> <补丁>` 检查。
完整包和公共范例见[交付记录](../../../release-materials/provenance/semver-platform-layout-20261204.json)。
