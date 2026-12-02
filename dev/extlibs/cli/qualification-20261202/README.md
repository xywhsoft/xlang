# CLI 双平台验收

Windows x64 和 Linux x64 的 CLI 专项门禁分别通过 67 和 66 项，
包括各 11 个独立程序、三组 C/XLang 范例、原生输入与 XLang
字面量、公开 `parseOs` 两种宿主参数、生成的 C ABI。保留 48
组旗标选择/83 个分配故障点、36 组默认值/882 个故障点、结果
寿命和立即恢复检查。Linux C 同时启用 ASan、UBSan 和泄漏检测。

原投影探针仍直接调用 `xcli_parse`。用 `import cli` 拉入真实解析器
和包声明的常驻读取 ABI；伴随 C 只构建独立的原生输入对照。不能用
wire-only 测试实现链接这个探针，否则会失去原生容器验证。第一轮未带
清单时 JIT 通过、AOT 未找到 `xlValueReadEndV1`，符合独立产物需要
声明 C 常驻依赖的合同，未修改编译器或扩展库实现。

从仓库根执行 `release/win_x64/extlibs/cli/test/check_c.ps1` 或
`bash release/linux_x64/extlibs/cli/test/check_c.sh`。Linux 使用原生
文件系统执行，并可用 `CLI_KEEP_LOGS=1` 保留逐进程日志。

`release/` 不进 Git。从原始包复原时，在仓库根运行
`git apply --check --unidiff-zero --directory=release/win_x64/extlibs/cli <补丁>`，
其中 `<补丁>` 为本目录 `package.patch`。通过后去掉 `--check` 应用；
Linux 换成 `release/linux_x64`。本地源包归档及验证证据见
`dev/release-materials/provenance/cli-extension-runtime-20261202.json`。
补丁不修改生产源码、公开签名、依赖清单或 ABI。两平台安装的是同一
版本包；详情页已生成本地候选，未公开部署。

发布目录的 IDE 命令列表在两平台已含 `import cli` 及三个公开函数。
新生成的候选与这些签名一致，但旧目录的编译器绑定不匹配，且全局候选
还包含大量非 CLI 变化，所以本批不替换 IDE 命令列表。
