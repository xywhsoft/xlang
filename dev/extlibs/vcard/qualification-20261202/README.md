# vCard 双平台验收

Windows x64 与 Linux x64 各 74 项符合预期，各 17 个独立程序。
保留三个应拒绝的负例：对目录写入的 GCC 和 JIT 路径、错误的 C 原型。
原语言字典最小复现、中央创建范例及原生/类型化/混合字段都通过。
3.0 创建和 4.0 折行范例的 C/XLang 输出一致，逐字节核对 `.vcf`；
336 个合法、352 个非法折行输入与 224 个实际分配故障全部保留。

读取探针在禁止分配时打开并读完字典和嵌套数组，重复读取同一字符串槽位
2000 次保持相同借用指针，并拒绝未识别的句柄。固定构建样本的三种输入
表示均为两次分配、一次扩容；不是对所有输入或整体性能的保证。

Linux 首轮在把整个 XRT 编入 sanitizer C 夹具时超时。第二轮仅启用
包和测试所需的模块，未改变 sanitizer、用例、超时上限或生产实现。
本轮不重复可选的第三方 vobject 检查。接口仍是常用字段值映射，
不宣称完整 vCard 规范认证。旧 M1 只关闭本包。

从仓库根执行 `python tools/check_vcard_read_views.py --runtime <平台发布目录> --out <新目录>`；
Linux 原生执行时加 `--sanitize`。包内 `test/check.ps1` / `check.sh`
也调用它。`release/` 不入 Git；从原包复原时用
`git apply --check --unidiff-zero --directory=release/win_x64/extlibs/vcard <补丁>`
检查本目录 `package.patch` 后应用。Linux 换相应平台目录。
归档、输入版本与两轮现场见
`dev/release-materials/provenance/vcard-extension-runtime-20261202.json`。
官网详情已生成本地候选；未部署。IDE 两平台原导入和两个签名都齐全，
没有公开 API/ABI 或 IDE 主线变化。
