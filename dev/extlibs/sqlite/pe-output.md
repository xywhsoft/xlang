# SQLite 独立程序的 Windows 写出检查

[历史记录](../../extlib_blockers/sqlite_windows_aot_truncated_20261030.md)保留了构建返回成功、PE 文件不完整的现场。2026-12-28 在安装版和此前的隔离编译器上运行管道测试，读取端收到 512 字节后断开。两版均返回 0，诊断数为 0。此实验确认写出错误可以被忽略。历史磁盘短写的具体触发条件以及另一次 Linux 无诊断退出仍未确定。

## 本地复验

在 Windows x64 仓库根目录运行。第一条命令需要 GCC 和 Python，构建只用于验证的 TinyCC 动态库。第二条命令使用本机发布目录中的编译器。

```powershell
python -B -X utf8 tools/check_sqlite_pe_output.py
pwsh -NoProfile -File tools/check_extlib_sqlite.ps1
```

- 实际断管由 [TCC 写入探针](../../../test/support/tcc_pe_short_write_probe.c)触发。正常文件为 2,098,688 字节。三个版本的正常文件摘要一致。修复版断管后返回 -1 并报告一次错误。
- [测试专用编译单元](../../../test/support/tcc_pe_faults.c)替代测试 DLL 中的 libtcc.c，覆盖文件头、填充、节内容、首次刷新、定位、校验和回写、最后刷新与关闭。在新文件和已存在中文文件名两种场景中执行。节写入失败时再模拟关闭失败，核对保留的是首个错误。另测输出文件被占用、同名临时文件冲突及正常替换。故障开关只存在于测试 DLL 中。
- 在隔离目录将验证 DLL 链接到既有编译器资源，再用同组 xl.exe 和 xl.dll 构建 SQLite 的 test/file.xl。8 个故障场景中 xl build 均以 1 退出，原 EXE 内容不变。正常程序通过中文路径、独立连接、写锁恢复和只读访问测试。使用未注入故障的修复版 DLL 跑原包级检查，82 项通过，16 份 PE 头和区段完整，3 个截断对照均被拒绝。

## 生效边界

Windows 普通目标在同一目录独占创建临时文件，完成写入、刷新和关闭后再替换。该目录需要创建和替换文件的权限。只读文件、目录和重解析点会被拒绝。命名管道直接写入并检查结果。EXE 和 DLL 的保护范围是本次写出的 PE 文件，导出符号的 .def 文件仍独立生成。未验证断电持久性。

[本轮验证记录](../../release-materials/provenance/extlib-maintenance-sqlite-pe-20261228.json)包含输入摘要、两套编译器结果和独立产物信息。安装版 xlc.dll 尚未替换。将来更新发布物时，还需用随包 DLL 重跑原始断管探针和 SQLite 检查。
