# FIX 构帧借用视图与双平台验收

`fix.build` 通过公开读取接口借用有序数组，每次仅打开一个字段字典。
数组、字典和字段文本不再映射到一棵完整的 XRT 快照。C/XLang 仍共用
构帧实现与所有权合同；纯 C 用共享 wire 读取实现，不链接语言 DLL。
读取伴随范围检查和持有/释放。已有输出缓冲和报文复制不变。

同一 64 字段用例，旧快照路径在 0 至 127 的分配预算下都失败；新
路径在 Windows/Linux 的 JIT 和独立程序中都从预算 19 开始成功。
这计的是测试调用的逻辑分配预算，不是生产耗时或整个程序的分配数。
原 M1 最小源用已有快照的旧包也能通过，不能把这次性能改动描述成
修复现行旧包无法构帧。真实 cgen 检查不再引用全量快照入口。

Windows 80、Linux 84 个阶段全部通过，各有 17 个独立程序。保留原
M1 最小源、八个生成原型、三组双语输出、374 条独立标签语料、报文
字节独立复算、分配故障恢复与 Linux sanitizer。新覆盖验证类型化
和混合字段、空值及坏字段失败后重新写入。只关闭 FIX 的 M1。

从仓库根运行 `release/win_x64/extlibs/fix/test/check.ps1` 或
`bash release/linux_x64/extlibs/fix/test/check.sh`。需要 GCC、Python 3.10+
和同平台发布物；Linux 使用原生可执行文件系统。配套样例路径为
`release/<平台>/examples/extlibs/net/fix.xl`。

`release/` 不进 Git。用 `git apply --check --unidiff-zero --directory=release/win_x64/extlibs/fix <补丁>`
检查本目录 `package.patch`，通过后去掉 `--check` 应用；Linux 换成相应
路径。源包归档、共享的 wire 读取头与实测指纹见
`dev/release-materials/provenance/fix-extension-runtime-20261202.json`。
未修改编译器和公开 API/ABI；更新后的官网详情只生成本地候选，未部署。
