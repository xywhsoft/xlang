# INI 插值借用与双平台验收

插值用 XRT 字符串视图比较引用名，复用相对引用的节；命中后按条目
身份检测循环。查找仍为线性，路径循环检查最坏仍为二次，不宣称复杂度
整体改变。x64 堆帧从四个指针减到三个指针，输出缓冲结构移到栈上。
保留精确大小的结果复制，不让短结果长期占用缓冲的初始容量。

同一 C 夹具仅替换模型，1/64 次引用且输出同为空串。旧模型两端各为
6/132 次分配，新模型 GCC、TCC JIT 和独立程序均为 3/3，扩容皆为零。
大小写不敏感的跨节同名键、循环/缺失诊断边界、配置销毁后的结果寿命
及旧限额/OOM 正例仍通过。8192 深链在 256 KiB 栈下通过。

Windows 109 项符合预期，含两条访问负例；两端各 23 个独立程序。
Linux 原生快照含 ASan、UBSan、泄漏检查，运行前后文件哈希和 boot
身份未变。Windows 首轮功能全部过，但运行间 Linux 门禁脚本变化，
指纹守门拒绝；随后用固定输入完整重跑。不是 GCC 内部错误复发。
历史 GCC ICE/WSL 原因未定位，INI 仍为 R；通用列表装箱开销仍由主线处理。

从仓库根运行 `release/win_x64/extlibs/ini/test/check.ps1` 或
`bash release/linux_x64/extlibs/ini/test/check.sh`。配套双语样例为
`release/<平台>/examples/extlibs/data_format/ini.xl` 和 `ini_c.c`。
从原始包复原时，以 `git apply --check --unidiff-zero --directory=release/win_x64/extlibs/ini <补丁>`
检查并应用本目录 `package.patch`；同法在样例目录应用 `example.patch`。
Linux 换相应平台目录。归档与证明见
`dev/release-materials/provenance/ini-extension-runtime-20261202.json`。
未修改主线、公开接口或 ABI。官网详情仅生成本地候选，未部署。
