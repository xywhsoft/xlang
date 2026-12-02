# netrc：语言字典可构造，写出拒绝

2026-12-03，当前 Windows x64 发布物。原
`dev/extlib_blockers/netrc_constructor_literal.xl` 仍然失败，但错误不在
构造器。更窄的 `netrc_language_document_write.xl` 不调用 `netrc.parse`。
构造及 `hostNames()` / `macroNames()` 已完成，打印
`language document constructed: PASS`，随后 `stringify()` 抛
`ConfigError: netrc document must be a dict`。`check` 与 `build` 均
退出 0，JIT 与独立 EXE 均退出 1。原中央测试的解析来源路径通过。
当前轮次未以 Linux 重验此包。

## 同日双平台补验

新增 [非空文件复现](netrc_language_document_save.xl)，仅使用合成
主机和宏及临时目录。两平台均为 check/build 0，JIT/独立程序 1；
`stringify` 的旧复现同样如此。由 `netrc.parse` 生成的对照可保存、
重新加载并读取主机和宏；同样结构的语言字典在 `save` 被拒绝，
诊断是 `netrc document must be a dict`。原目标字节不变，临时目录在
退出时清理。Linux 使用发布宿主和同一包源码的隔离副本，未安装新包。

```powershell
./release/win_x64/xl.exe run dev/extlib_blockers/netrc_language_document_save.xl
```

另需区分内部的 `xl6DictErasedVisitKeysV1`：它只遍历键，只针对原生
字典，不是公开 `xl_value_read.h` 的 C/XLang 通用键值借用合同。
不应在包里再维护一条私有调用路线。建议主线给现有 read scope
补一个顺序键值访问入口，预先验证策略与生命周期、线性推进、在同一
作用域消费借用项，支持及早停止并保留首因。随后用同一写出器验收原字典
复现、非空文件回读、输出顺序、深层/大字典与失败时旧文件保留。

双平台记录位于 `F:/xlang-validation/netrc-write-qualification-20261203`：

| 证据 | SHA-256 |
| --- | --- |
| `windows-d79bff6751784700bb1ad500b19c2f63/results.json` | `3a6fe537f493563fffd32032e1bd14245647876dbe5e9dd6dfbe0826bbde230d` |
| `linux-9ESvsD/status.txt` | `80b0294b20bf99a93dbbd543e21cad33b7da7dab4631423ca1a453116dbb1363` |
| `linux-9ESvsD/inputs.sha256` | `f27b8309487e8613d72fc2dea7fe72f7f2a0125cf95fe5b3a96c144423897247` |

## 首次复现与定位

```powershell
./release/win_x64/xl.exe check dev/extlib_blockers/netrc_language_document_write.xl
./release/win_x64/xl.exe run dev/extlib_blockers/netrc_language_document_write.xl
./release/win_x64/xl.exe build dev/extlib_blockers/netrc_language_document_write.xl -o build/test/netrc-language-write.exe
./build/test/netrc-language-write.exe
```

`src/netrc.xl` 的构造器使用语言 `type` 和索引，都能读到字典。
同一条错误文本也出现在 `xrt_netrc_writer.c` 的 `xrtNetrcStringify`；
这里直接要求 `xrtValueType(document) == XVALUE_OBJECT`，没有对语言
容器使用公开读取接口。`save` 调用同一个 stringify，应一起补测。
不能把这一现象描述为通用 `type` 或跨文件构造失败：单独导入一个
断言 `type(value) == dict` 的类，变量和内联字典的 JIT/AOT 均通过。

建议把该写出边界接入公开读取协议，让纯 C 和 xlang 复用同一写出器，
保持主机与宏的顺序、`default` 最后写出、配额和首因。不应转 JSON、
复制整树或识别私有句柄。主机/宏数量可很大；不能用会反复从头扫描
的字典序号读取来替换当前线性遍历，须先核实是否有公开单次游标。
改后保留原构造复现，并新增非空语言字典的文件往返。

12-03 接口核查：`docs/native-container-read-views.md` 明确 `Object/Dict`
的 `At` 会扫描到指定序号；对整个 `hosts` / `macros` 循环使用会退化。
`xl6DictValueIteratorCreateCheckedV1` 的原生路径调用
`xl6DictIteratorSnapshotErasedV1`，创建游标时走 `clonePinned`，推进时
生成拥有型当前项（`xl6DictIteratorAdvanceViewV1` 只是不复制键）。
这不是同一个只读借用范围内的线性游标。本轮不接入这两种替代实现，
保留阻断与原回归。

Windows `xl.exe` SHA-256：
`ff7e5c7d531a7a157e262b341cea39fbed472d57722f1f4f610cccb45345ba1d`；
`xl.dll`：`40f219aa9f2b0cdc73e397939bba974325181865bca3d636d9db51803e82f341`；
`xlc.dll`：`af062d1e2066000ae2b5349cd7c12698704a90ae28b8cf7a04bf9cfe0229d218`。
