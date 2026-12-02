# shellwords 容器输入复验

`join` 的语言构建通过 `xl_value_read.h` 借用 XLang 数组或 XRT 数组，
每次调用打开并关闭一次读取范围，与纯 C 路径共用单一输出编码。
没有数组快照、输入字符串复制或逐参数中间字符串。读取有范围校验、
持有和释放等成本，不称零桥接开销。纯 C 继续直接编译
`shellwords_native.c`，不引入语言头文件或运行时依赖。

Windows 76 项过 72，Linux 原生 74 项过 70。旧 `join` 字面量、原
中央用例、类型化空/非空数组、错误后重新写入和三组双语范例过。
四处失败均是 `split` 返回的 XRT 数组跨表示比较，JIT 与 AOT 各两处。
两平台的 128 个故障预算中各触发 30 次，全部异常匹配且恢复正确。
没有降低原相等断言，不签收整包，也不修改主线。

从仓库根运行 `release/win_x64/extlibs/shellwords/test/check.ps1` 或
`bash release/linux_x64/extlibs/shellwords/test/check.sh`。后者需要
Linux GCC、Python 3 和原生可执行文件系统。两平台脚本均需对应的
`release/<平台>/examples/extlibs/data_format/shellwords.xl` 样例。
默认门禁保留非零结果，主线修复 M6 后须重跑。

仓库不跟踪 `release/`。从原始包复原时，运行
`git apply --check --unidiff-zero --directory=release/win_x64/extlibs/shellwords <补丁>`，
补丁为本目录 `package.patch`。通过后去掉 `--check` 应用；Linux 换
相应平台目录。源包归档、运行时指纹、四处失败证据见
`dev/release-materials/provenance/shellwords-extension-runtime-20261202.json`。
两平台本地已有同一补强包；官网仅生成候选。IDE 现有命令目录含四条
原签名与导入语句，本次没有公开入口变化。
Linux 安装后从实际发布目录的工具重跑了原 `join` 最小源，退出 0，
输出 `one 'two words'`。
