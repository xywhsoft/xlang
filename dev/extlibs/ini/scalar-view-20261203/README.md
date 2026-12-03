# INI 标量读取

整数、浮点数和布尔值通过 XRT 字符串视图读取原文或插值缓冲。不会扫描
已知长度的插值输出寻找 NUL，也不会复制成临时字符串；格式诊断按实际长度
截取。`get` 仍返回精确大小的独立文本，`getRaw` 的借用规则不变。

分配预算覆盖普通与插值标量、配置大小写规则、旧诊断清理、查找缺失、空值、
输出限额、OOM 及失败后输出参数不变。C 和 XLang 的 `profiles` 范例覆盖普通
整数和插值布尔值，经编译器直跑与独立程序验证输出一致。

补丁相对上一版 INI 包目录。应用前使用
`git apply --check --unidiff-zero --directory=release/win_x64/extlibs/ini <补丁>`，
Linux 替换对应目录。归档与指纹见 `dev/release-materials/provenance/ini-scalar-view-20261203.json`。
历史 GCC ICE、WSL 中断根因和通用字符串列表装箱仍未关闭。
