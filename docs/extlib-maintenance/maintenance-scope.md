# 普通扩展库维护与验收

本轮维护 112 个 Windows x64 顶层公开包，另有 10 个旧版 HTTP 兼容分包。共 122 个，按实际包名逐项验收。起始等级用于安排顺序，保留原有评级以便核对。

| 起始等级 | 包数 | 初始状态 |
| --- | ---: | --- |
| D | 44 | 有未关闭的阻断 |
| C | 12 | 需复核风险 |
| B | 10 | 通过部分专项验证 |
| A | 46 | 有历史包级通过记录 |
| L | 10 | 旧版 HTTP 分包，维护已公开的兼容行为 |

## 验收方法

1. 每个包先核对实际安装的清单、公开接口、支持平台和文档。用正常用户场景复现已知问题，保留原始正例、反例及对照。
2. 修复后运行对应的包级测试和可执行示例，验证输出、退出状态、错误路径和资源释放。涉及原生绑定时，核对 C 接口、所有权及 JIT 与独立编译结果。危险负例只做静态检查。
3. 按包的支持范围复验平台和依赖。需要真实设备、模型或服务的项目分别登记实际结果。模拟测试只证明所覆盖的路径。
4. 每个包完成前记录验证入口、源码或交付指纹、实测环境和结果。只解决共同问题时保留其余待验项。公开接口变更时按[同步规则](../扩展库IDE命令目录同步规则.md)更新配对目录。

## 共性问题

- **M2** 涉及 26 个包。[原始集合](../../dev/extlibs/qualification/check_native_retirement.py)覆盖 32 个包内顶层正例，另有最小复现和对照。独立程序必须正常退出，资源析构恰好执行一次。详见[故障记录](../../dev/extlib_blockers/global_native_class_aot_fini.md)。
- **M3** 已确认涉及 8 个包。导入方调用私有构造器应在编译检查时得到访问权限诊断。原有公开工厂必须可用。

### M3 编译检查

用 [访问权限回归脚本](../../dev/extlibs/qualification/check_constructor_access.py) 检查 8 个扩展库的 9 个原始负例、8 个正常用例和 7 个本地夹具。原始负例覆盖 14 个私有调用点。对照前端错误接受所有负例。修复后的 Windows x64 源码前端通过全部 24 项，包括别名、泛型、继承、公开重载和分文件工厂。另做 588 次导入和用例静态检查，保留 memcached、com、xhttp.body_file、xhttp.client 的 4 项既有失败，未出现新的失败。SHA3 调整后的正常用例已在安装版 JIT 和独立程序运行通过。

包内工厂可以跨文件使用本包构造器。导入方只能使用可访问的重载。编译器先选中重载，再按导入实例检查权限。安装版编译器的复验命令如下。

```powershell
python -B -X utf8 dev/extlibs/qualification/check_constructor_access.py
```

“源码通过”只表示原始阻断在对应源码测试中通过，安装包和完整包级验收另行记录。

### COM 与 Memcached 的 Windows 复验

2026-12-27 更新了两份中央用例。[验收记录](../../dev/release-materials/provenance/extlib-maintenance-com-memcached-20261227.json)列出使用的编译器、输入摘要和各阶段结果。

- COM 使用测试专用的 C 派发对象，通过公开的 attach 接口接管。中央用例和包内 32 项检查通过，包括本地 Scripting.Dictionary 服务器、具名参数、引用参数和自动清理。初始验收范围为 Windows x64 的 IDispatch 晚绑定。
- Memcached 使用 Buffer 解析应答，逐条检查 items 中的数据和十进制 CAS 字符串。增加内含 NUL 的值及尚未收齐 END 的帧。中央用例、C 和 xlang 协议测试、回环测试、示例及独立程序通过。真实服务和 Linux 待复验。旧环境复用[安装目录修正补丁](../../dev/extlibs/memcached/windows-layout/package.patch)时，以 release/win_x64 为根，用 git apply --check --unidiff-zero 先检查，再应用。

### 字符串与文本处理的 Windows 复验

2026-12-27 在安装版完成 [3 个包的 98 项检查](../../dev/release-materials/provenance/extlib-maintenance-text-20261227.json)。cString 原有 c_size 插值失败未再出现，逐行比对了包含内嵌 NUL 的六行记录。chardet 在借用返回值的每个调用点核对复制路径，并用错误接管的反例验证检查有效。xregex 覆盖原生对象所有权与分配失败。三个包均运行了 C 和 xlang 示例及独立程序，其他平台单独验收。

### 调度、文本与数值工具的 Windows 复验

2026-12-27 用各包默认的 test/check.ps1 完整运行 crontab、css、floatEnv、fuzzy、langdetect、qr、slugify、units。八个包的示例和独立程序均通过。[逐包记录](../../dev/release-materials/provenance/extlib-maintenance-windows-core-20261227.json)保留了测试入口、原始日志摘要、整包文件指纹和验证重点。执行前后复核了编译器、脚本与包文件，未发现变动。Linux 的独立对照和内存检测仍按各包要求另验。

### Windows PowerShell 脚本编码

2026-12-27 将 Windows PowerShell 5.1 的实际解析结果与 UTF-8 解析结果逐个对照。119 份脚本中有 14 份在代码页 936 下丢失可执行语句，其中 7 份报语法错误。其余脚本可能跳过检查，例如 TAR 的关闭后回滚。仅为对应的 14 份包内脚本补充 UTF-8 BOM，正文未改。修复后 119 份均通过解析对照。

在旧安装目录执行以下命令可以复核。需要修复时加 -AddBom。该选项只修复维护范围内解码有差异的包内测试脚本，中央脚本只读。

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File dev/extlibs/qualification/check_windows_guards.ps1
```

[编码对照与包级记录](../../dev/release-materials/provenance/extlib-maintenance-guard-encoding-20261227.json)保留修复前后的摘要。重新运行 gettext、pinyin、srt、md4c 的完整 Windows 默认检查，共 223 项通过。其中 gettext 独立程序完成 156 个 PO 用例和 98 次真实分配失败检查。其他十个包的功能验收单列，脚本解析通过只说明执行语句已恢复。

### TAR 关闭后回滚

2026-12-27 在 Windows 复现了写入流关闭、提交改名失败后，销毁阶段再遇低内存会残留一个临时文件的问题。现在创建事务时通过 XRT 打开共享只读句柄，核对设备和文件标识。写入流照常刷新、关闭后再提交。改名失败可重试，放弃时按持有的句柄清理，提交成功只关闭句柄。无法确认文件身份时创建事务失败。

[验收记录](../../dev/release-materials/provenance/extlib-maintenance-tar-20261227.json)包含原始探针对照、重试和完整包级结果。修复后未触发分配，也没有残留临时文件，原目标保持不变。读取、写入、长整数、文本元数据、XZ 互操作和独立程序均通过。覆盖提取失败时保护旧文件是[另一个问题](../../dev/extlib_blockers/tar_overwrite_failed_entry.md)，继续保留。

[安装目录修正](../../dev/extlibs/tar/windows-layout/package.patch)和[关闭后回滚](../../dev/extlibs/tar/closed-rollback/package.patch)以平台目录为根。旧包在独立副本用 git -c core.autocrlf=false apply --check 校验后应用补丁，并按上节复核脚本编码。验收日志须包含 closed transaction rollback OOM 通过记录。

### RSS 测试运行库

2026-12-27 两次复现 RSS 用全量 XRT 编译 C 测试运行库时超过 180 秒。[补丁](../../dev/extlibs/rss/test-runtime/package.patch)改用 RSS、xml.dom、xml.sax、_expat 清单声明的模块，再加上测试所需的内存诊断。保持原超时、优化选项和断言。Windows 默认测试的 [85 项检查](../../dev/release-materials/provenance/extlib-maintenance-rss-20261227.json)全部通过，包含 RSS、Atom、三组 C 和 xlang 示例，以及原语言对象投影用例。

### 原生依赖与独立程序复验

2026-12-27 修复了 crc32、md5、murmur3、sha3、siphash128 的 [XRT 头文件依赖与测试数据路径](../../dev/extlibs/native-runtime-includes/package.patch)，并更新目录迁移后的示例入口。[Windows 逐包记录](../../dev/release-materials/provenance/extlib-maintenance-native-20261227.json)区分了完整通过和中途失败的步骤。murmur3 完整通过。crc32、md5 的中央用例正常，但带顶层哈希器的公开示例在退出时失败。siphash128 核心用例也有退出异常。这三个包与原 M2 集合分开统计。sha3 仍要求安装版编译器拒绝两个私有构造器。Linux 脚本只做了语法检查。

### COM 开发工具链

2026-12-27 源码驱动加载开发目录的 TinyCC 导入定义时缺少 CoUninitialize。为 OLE32 和 OLEAUT32 补上用例实际依赖的 18 个符号。中央用例经源码版即时运行和独立程序输出一致。[导入验证](../../dev/release-materials/provenance/extlib-maintenance-com-tcc-20261227.json)区分实际执行的扩展测试与仅做链接检查的 ReleaseStgMedium 夹具。给 tools/check_native_com_link_inputs.py 增加 --extension-pe 参数可以核对独立程序的两个 DLL 导入表。

### 完整源码编译器复验

2026-12-27 从固定源码构建公开接口测试驱动，1,530 个编译单元输入复核通过。[编译与运行记录](../../dev/release-materials/provenance/extlib-maintenance-source-20261227.json)包含构建摘要、测试入口和退出码。可为 check_constructor_access.py 同时指定 --frontend 和 --source-driver。诊断前端逐项核对全部调用点，公开接口驱动另验正常源码能生成类型化中间表示、负例首条诊断符合预期。两轮各通过 24 项，未执行负例。

源码版对 COM、Memcached、SHA3 的中央用例均可即时运行、生成独立程序并正常退出。M2 的局部变量对照成功析构，顶层最小例仍未析构。crc32、md5 的公开示例及 siphash128 核心用例也在独立程序退出时失败。未替换安装版编译器。

### M2 原生对象退出清理

2026-12-27 更新了 30 个 Windows 包的清单，逐类声明 43 个仅拥有原生资源的析构绑定。[使用约束与复验方法](static-native-leaves.md)列出适用条件、测试命令和不能使用该声明的情形。[逐包记录](../../dev/release-materials/provenance/extlib-maintenance-native-leaf-20261227.json)包含包指纹、用例路径、生成的注册数量、输出摘要和安装版退出码。[清单补丁](../../dev/extlibs/static-native-leaves/package.patch)在包含 extlibs 目录的平台根应用，保留原文件换行。

- 增量构建的 Windows x64 源码驱动通过 32 个原始顶层用例、5 个对照及 crc32、md5、sha3、siphash128 的 4 个补充用例。隔离副本和运行目录的两次结果一致，JIT 与独立程序均正常退出且输出相同。专用探针确认每个对象恰好析构一次。19 项无效声明均在编译时被拒绝，未声明的同名类仍不获得清理权限。
- [完整源码驱动复验](../../dev/release-materials/provenance/extlib-maintenance-native-leaf-full-20261227.json)使用提交 `8b2fb0d31` 的源码，逐一核对了 2,765 个源文件。1,530 个编译单元中复用 978 个缓存对象，重新编译 552 个。41 项的源码、清单、注册数和输出均与增量构建一致，专用析构探针通过。此项只覆盖该提交的退出清理机制。
- 同一批输入使用安装版编译器均能检查、即时运行和编译。32 个原始正例与 crc32、md5、siphash128 的独立程序仍在退出时失败，5 个对照和 sha3 示例正常。安装版编译器、便携包及其他平台另行复验。普通包级用例未直接观测每个内部析构器。
- 本次只同步两处 Windows IDE 数据。公开命令和文档条目不变，14 项目录测试通过。整套交付核验在更新前已报告 xl.exe 与原索引摘要不同。

### JSON5 数值转换及命令行复验

2026-12-27 的[验收记录](../../dev/release-materials/provenance/extlib-maintenance-float-20261227.json)区分了安装版与隔离版。JSON5 返回的整数可以显式转换成双精度，`as float` 仍执行精确类型检查。详见[类型转换规则](../类型转换规则.md)及[转换用例](../../test/cases/stdlib_dynamic_f64_conversion.xl)。

- 安装版执行 JSON5 的 Windows 默认脚本，在前 61 项通过后仍报数值转换错误。隔离版使用相同包、脚本及命令行入口，64 项通过。源码驱动另跑 10 个 JSON5 用例及 2 个浮点用例，JIT 与独立程序的输出一致。可选第三方参考对照、Linux 和正式交付仍待验。
- 隔离版使用增量构建的编译器对象及重新预编译的 1,663 个对象。测试用 xlc.dll 提供 TinyCC 和预编译资源。不能将它单独替换到运行目录。M2 的 41 项通过源码驱动和命令行两条路径，M3 的编译检查各通过 24 项。两处 IDE 目录已复验，公开命令内容不变。
- 表中本次新增的“两版复现”指安装版与数值修复前的源码驱动。money、shellwords、netrc、toml 的正例均能编译，在 JIT 和独立程序中失败。三个 XML 类型均在导入时失败。未执行伪造句柄的负例。

### XML 公开类型候选

2026-12-27 仅在临时副本应用[候选补丁](../../dev/extlibs/xml-public-types/candidate.patch)。验证所用命令行版本和环境见[浮点转换复验记录](../../dev/release-materials/provenance/extlib-maintenance-float-20261227.json)。安装目录和 IDE 仍保留原来的 XML 接口。

- `Node`、`Element` 和 `Reader` 可用于类型标注，调用方须通过公开工厂取得实例。接管指针的构造器和 Element 的内部字符串构造器为私有。Reader 接管工厂交出的单个引用，迭代器单独保留引用。XML 树只持有原生节点及文本。SAX 公开工厂只打开内存和文件读取器，未开放附带回调的原生推送入口。
- [验证脚本](../../dev/extlibs/qualification/check_xml_exports.py)接受 `--cli` 指定编译器。先检查 8 个访问负例，全部拒绝后再运行 20 个正例。隔离命令行的类型标注、边界、分配失败、中央用例、示例及跨包互操作通过，JIT 与独立程序输出相同。原安装版错误接受了三个指针构造器和一个字符串构造器，脚本在运行正例之前退出。未执行任何负例。
- 暂不将补丁应用到安装目录。交付前仍需验证匹配的正式编译器、修正联合脚本的旧布局和旧诊断预期、复验原生 C 与其他平台，再更新公开说明和 IDE 目录。

### Money 与 Shellwords 的数组比较

Windows x64 安装版在原始分摊、拆词和两个独立数组用例中均能构建，JIT 和独立程序均触发断言。源码修复只连接 XRT 数组和经运行时确认的语言数组，保留同来源比较与非数组句柄的语义。读取期间保护两侧容器，比较嵌套数组时沿用集合的递归上限。内联元素按原有投影规则逐个转换。

[回归脚本](../../dev/extlibs/qualification/check_mixed_arrays.py) 接受 `--cli <配套的 xl.exe>`。12 项检查、JIT 和独立程序均通过，两个执行路径的输出一致。覆盖空数组、嵌套、内嵌 NUL、UTF-8、大整数、浮点舍入、空值和类型不匹配。另用 [原生测试](../../test/support/mixed_array_equality.c) 核对占用冲突、深度限制和分配失败后的复用。三个字节串裁剪用例没有引入类型化数组模块。

在隔离目录运行两个包原有的 `test/check.ps1`，Money 通过 54 项，Shellwords 通过 81 项，均未跳过独立程序。测试使用源码编译器与配套的临时运行时，未替换已安装的发行文件。[逐包指纹和结果](../../dev/release-materials/provenance/extlib-maintenance-mixed-arrays-20261227.json) 记录了复测范围。

### Netrc 语言字典与文件写出

Windows x64 的公开读取头文件已与同一 SDK 内的运行时头文件对齐，编译器和 DLL 未替换。写出器在读取期间借用字典和宏数组，按顺序处理普通主机，最后写出默认主机。独立 C 保持只依赖 XRT。

主目录完整包级检查通过 94 项，涵盖 396 份引号语料、Python 互通、C 和语言示例、失败注入、JIT 与独立程序。另跑 7 个用例，原始语言字典写出和保存均通过。新增用例验证非法宏行导致保存失败时原文件不变，修正后可再次保存。IDE 的 14 项测试与两处新鲜度检查通过，公开入口数量未变。Linux 只做了脚本语法检查。

[可回放补丁](../../dev/extlibs/netrc/package.patch) 覆盖 8 个包文件和公开 SDK 头文件。[逐项证据](../../dev/release-materials/provenance/extlib-maintenance-netrc-20261227.json) 记录补丁前后指纹。

### TOML 日期与跨来源字典比较

已更新 Windows x64 的 [TOML 写出器](../../dev/extlibs/toml/package.patch)。写出时直接读取语言字典、表数组和内联表，保留解析器及构造器产生的四类日期时间。普通字典即使字段相同也仍为表。原始根字典、中央用例、日历、分配失败、新增写入用例、独立核心及说明示例共 7 项，在主目录通过检查、JIT 和独立编译运行。保存失败后原文件内容不变。

- 安装版完整检查在 80 项通过后，仍停在原始 `test/boundaries.xl:63`。解析出的空表与语言空字典比较失败，已在主目录复现 JIT 和独立程序的断言，未调整原断言。
- 源码版改用独立的容器比较组件，按键的实际字节比较，区分缺失键与空值。独立 [字典用例](../../dev/extlib_blockers/native_object_equality.xl) 和数组等共 13 项通过。新增原生回归覆盖名义类型隔离及分配失败后的复用。
- 同一套源码编译器在隔离环境通过 TOML 95 项、Money 54 项、Shellwords 81 项和 Netrc 94 项，均包含独立程序。IDE 两处目录检查通过。参见[指纹与结果](../../dev/release-materials/provenance/extlib-maintenance-toml-20261227.json)。尚未交付新编译器，Linux 只检查了脚本语法。

### SingleInstance 双上下文并发

Windows x64 安装版已通过[完整 43 项检查](../../dev/release-materials/provenance/extlib-maintenance-singleinstance-20261227.json)，包括争锁、释放、重获锁及独立程序。两个线程使用绝对路径并保持进程目录不变。恢复原有切换目录配置会使脚本串行，已保留[对照模式与说明](../../dev/extlib_blockers/singleinstance_context_execution.md)。Linux 只核对了两个脚本的语法，待运行。

### 旧版 HTTP 兼容分包

首轮[离线回归](../../dev/extlibs/qualification/check_http_compat.py)覆盖 8 包的 13 个原始测试入口和[协议对象退出用例](../../dev/extlibs/qualification/http_protocol_globals.xl)。Windows x64 安装版与源码版均通过这 14 项的检查、JIT 和独立编译。独立运行仍有失败，两个完整检查均返回 1。见[分包记录](../../dev/release-materials/provenance/extlib-maintenance-http-compat-20261227.json)和[补丁](../../dev/extlibs/http-compat/package.patch)。

- 安装版独立运行通过 9 项。multipart 修正参数类型后，逐字节核对包含 0 和 255 的四段正文及重置重读。协议包的两个顶层用例退出失败，源码版按类登记五个析构函数后均通过。两个类共用同一 C 函数，分别登记。
- 源码版独立运行通过 11 项。两个版本的 body_async、body_codec、body_stream 均在输出正确结果后退出失败。自定义正文支持释放回调，流可以保有未完成的 Future，未对它们使用[仅限原生资源的声明](static-native-leaves.md)。
- 首轮 body_file 和 client 在检查阶段失败。文件正文的后续结果见下节。七包的历史快照与安装目录的内部头文件摘要不一致，记录中保留了两组指纹。Linux 尚未运行。

在根目录可用 `python -B -X utf8 dev/extlibs/qualification/check_http_compat.py --jobs 2` 复验。可追加 `--package xhttp.multipart` 单独检查，或用 `--cli` 与 `--packages` 指定配套的编译器和扩展库目录。

### 旧版 HTTP 异步文件正文

Windows x64 的 [文件正文绑定](../../dev/extlibs/http-body-file/package.patch)改为接管任务池登记的 AsyncFile 所有者。原文件和别名在转交后都显示已关闭。每次最多提交一次读取，Chunk 持有各自的数据租约。原来的 150 行导入错误已消除。使用安装版和源码版分别检查、即时运行、编译并执行导入用例，均返回 0。

- 新增的文件区间示例和边界用例在两个版本均通过，覆盖只写文件、重复接管、越界、实际长度不足、二进制、改变读取粒度、持有已取出的块和提前放弃。GCC 严格语法检查及 IDE 两处目录复核通过。
- 原顶层用例抵达末行并输出成功消息，随后两个版本的 JIT 和独立程序均报退出清理失败。保留该用例，单包检查仍返回 1。九包 17 项全部通过检查和构建，安装版完整通过 11 项，源码版完整通过 13 项。同一份边界用例在安装版 JIT 和独立程序各重复 8 次，每次均正常退出且测试目录无残留。首轮 14 项结果不变。client 和 Linux 的执行仍待解决。

在仓库根目录运行 `python -B -X utf8 dev/extlibs/qualification/check_http_compat.py --package xhttp.body_file`。详见[分包指纹和逐阶段退出码](../../dev/release-materials/provenance/extlib-maintenance-http-body-file-20261227.json)。

### 新旧 HTTP 包联合导入

Windows x64 上，九个旧分包单独使用时保留各自实现。与新版 `xhttp` 同时导入时，[编译入口](../../dev/extlibs/http-joint/package.patch)改用其动态库或静态库提供的同名函数。文件正文保留自身实现并复用公共辅助函数。九份快照及其登记的文件保持原样。新版 `xhttp` 只作为只读依赖。

[联合用例](../../dev/extlibs/qualification/http_joint.xl)覆盖 URL、标头、压缩与解码、表单、随机边界、文件区间和单槽流。读取下一块之前须释放当前借出的流数据块。原版因重复定义无法运行。两套编译器均已通过联合用例的检查、JIT、独立编译和执行。GCC 严格检查了九个编译单元，协议包的原生缓冲区测试通过。IDE 仅替换八份包清单指纹。

单独复验可运行 `python -B -X utf8 dev/extlibs/qualification/check_http_compat.py --joint`。引入客户端之前，九包共 18 项，安装版通过 12 项，源码版通过 14 项。原 17 项各阶段输出和退出码均未改变。当时顶层生命周期仍有失败，后续客户端结果见下节。详见[逐包指纹及结果](../../dev/release-materials/provenance/extlib-maintenance-http-joint-20261227.json)。

### 旧版 HTTP 客户端

[客户端补丁](../../dev/extlibs/http-client/package.patch)恢复 `xhttp.client` 导入。请求在调用期间借用 QueryParams，参数关闭后仍可使用已构建的 URL 和表单。网络引擎与 TLS 上下文通过运行时校验，客户端独立持有运行期间需要的资源。原生 C 脚本按声明包解析相对库路径。保留原包的 26 个快照文件。

调用方需要核对两处类型变化。自定义 TLS 配置改用 `TlsClientContext`。`HttpResult.takeTcp()` 和 `takeTls()` 返回可空的 `HttpUpgradeStream`，支持预读、消费、收发、排空和关闭。获取时检查传输种类，同一连接只能取走一次。

在仓库根目录运行 `python -B -X utf8 dev/extlibs/qualification/check_http_compat.py --package xhttp.client`。Windows x64 安装版和源码版在检查、JIT、独立构建及执行四个阶段均通过请求、报文交换、传输与回环示例。传输用例覆盖同步和异步 HTTP、私有根证书验证的 HTTPS、拒绝不兼容的 ALPN、TCP 与 TLS 升级、读取超时后重试和二进制发送。独立程序另连续运行 8 次。原生 C 用例、GCC 严格检查和 IDE 两处目录复核通过。

客户端刚接入时，十个旧分包共 22 项，安装版通过 16 项，源码版通过 18 项。原 18 项结果不变。两版仍有四项正文退出清理失败，安装版另有两项协议对象退出失败。Linux 和长时间负载尚待验证。详见[逐项结果与交付指纹](../../dev/release-materials/provenance/extlib-maintenance-http-client-20261227.json)。

### 旧版 HTTP 正文所有权与退出清理

[正文补丁](../../dev/extlibs/http-body-owners/package.patch)让 Body、BodyReader、BodyChunk、BodyStream、BodyStreamInfo 各自持有一份原生引用。更换 handle 会释放旧引用。对象退出时调用原有 C 析构入口，不再回写正在销毁的对象。Body.withTextNative 的语言参数改为 string，C 入口仍接收 cstring。测试覆盖中文与内嵌零字节。

Windows x64 下执行 `python -B -X utf8 dev/extlibs/qualification/check_http_compat.py --jobs 2`。安装版通过 22/24，源码版通过 24/24，隔离副本和安装目录结果相同。四项原有正文用例和两项新增所有权用例均通过检查、JIT、独立构建与运行。其余 18 项结果不变。当时安装版仍有 xhttp.protocol 的 boundaries 和 http_protocol_globals 在独立程序退出时失败，后续复验见下节。

另运行 `python -B -X utf8 dev/extlibs/qualification/check_http_body_owners.py`，两版都通过 3/3。[专用检查](../../dev/extlibs/qualification/check_http_body_owners.py)在临时副本记录全局对象退出和主动清空句柄时的析构次数、外部回调次数及顺序，另用未插桩包验证未读文件、部分读取的文件与保留数据块一同退出。Linux 和持续负载尚待验证。详见[逐项结果与交付指纹](../../dev/release-materials/provenance/extlib-maintenance-http-body-owners-20261227.json)。

### 旧版 HTTP 协议对象与联合复验

[协议补丁](../../dev/extlibs/http-protocol-owners/package.patch)将 Headers、HeadersIter、Cookies、SetCookie 和 MediaType 的桥接句柄改由语言对象管理，移除对应的五条原生析构声明。普通赋值仍共享所有者，替换句柄时释放旧值。迭代器保留独立快照。使用者应通过 clone() 复制对象，不能把借出的底层视图交给其他对象接管。

Windows x64 下用 `python -B -X utf8 dev/extlibs/qualification/check_http_compat.py --jobs 2` 复验十个旧分包。安装版和源码版在隔离副本、安装目录中均通过 **25/25**，包含原有的两项退出失败用例和新增的句柄替换用例。每项都检查编译、JIT、独立构建、程序输出与退出状态。两版分别在 JIT 和独立程序中完成 2,048 轮对象替换、复制、读取与释放。

另运行 `python -B -X utf8 dev/extlibs/qualification/check_http_protocol_owners.py`。[析构检查](../../dev/extlibs/qualification/check_http_protocol_owners.py)在临时副本核对提前释放和程序退出两个阶段，五个顶层对象均恰好释放一次。两版各通过 2/2。

在 PowerShell 中执行 `./tools/check_extlib_protocol_abi.ps1 -Package @('xhttp.protocol','xhttp.body') -WorkDirectory build/test/http-protocol-owners`，复跑需换用空闲目录。[联合检查](../../tools/check_extlib_protocol_abi.ps1)核对 50 个协议声明和 26 个正文声明，GCC 拒绝两份返回类型错误的析构声明。原生用例通过 96 次分配尝试、错误保留及数据块租约检查。[二进制拼接用例](../../test/cases/extlib_http_body_bytes.xl)在两版 JIT 和独立程序中通过。Linux 和持续负载仍待验证。详见[结果与交付指纹](../../dev/release-materials/provenance/extlib-maintenance-http-protocol-owners-20261227.json)。

### Volc 旧版 HTTP 依赖与服务模拟

[运行包补丁](../../dev/extlibs/volc-http/package.patch)针对三个 Volc 包及旧版 xhttp.client。核心包显式导入客户端，修复独立构建时 xrtMime 重复定义。客户端声明所需的 TLS 模块，避免只在宿主带齐模块的 JIT 中工作。每次请求等网络对象释放后再回收引擎。迁移工具兼容原声明和新的显式导入，8 项测试通过。

- volc.core 在 C 请求入口清零线程状态，参数被拒绝时不会沿用上次 HTTP 状态。传输超时返回空正文与明确诊断。签名、摘要和请求拒绝含零字节的文本参数，JSON 编码保留完整字符串。含零字节的响应报错，不返回截断结果。
- volc.phone 的 wait_task 把请求与休眠时间都计入期限。回环服务核对了正常响应、服务拒绝、任务完成、仍在处理、任务失败、超时和恢复。其他资源操作尚未逐项核实。
- volc.sts 的定型调用和声明调用都通过本地 GET 请求，核对查询编码、成功结果提取、拒绝响应以及无效时长、超时和角色字段。手机服务和 STS 的固定签名预览在 C、两版 JIT 和独立程序中摘要一致。

Windows x64 安装版、源码版在隔离副本和本地安装目录分别运行以下两项检查。

```powershell
python -B -X utf8 dev/extlibs/qualification/check_volc.py
python -B -X utf8 dev/extlibs/qualification/check_volc_transport.py --repeats 2
```

[离线检查](../../dev/extlibs/qualification/check_volc.py)每组 11/11，覆盖中央用例、输入边界和九个公开示例。[HTTPS 检查](../../dev/extlibs/qualification/check_volc_transport.py)仅在临时副本替换固定服务地址和测试信任配置，并校验测试标记。每组 JIT 一次、独立程序两次，共 36 次请求，逐次核对请求参数、正文与签名。运行需要 OpenSSL，可通过 `--openssl` 指定。另复验包内 Windows 脚本、两套编译器各 4 项 xhttp.client 用例以及 IDE 目录。Linux 仅检查 Bash 语法，整包运行、真实云服务与持续负载仍待验证。详见[验收记录](../../dev/release-materials/provenance/extlib-maintenance-volc-http-20261227.json)。

### BSON 原子保存与锁定回滚

Windows 拒绝替换已锁定的文件后，旧代码清理临时文件时再次分配内存转换路径。分配失败会留下临时文件，目标仍保留原内容。[原始阻断记录](../../dev/extlib_blockers/bson_atomic_save_cleanup.md)保留历史复现数据。

XRT 的本地分支 `fix/bson-atomic-cleanup-a0423366` 从 xlang 使用的 a0423366 基线修复文件事务。8bcad033 让写入和复制保留创建临时文件时的 UTF-16 路径，回滚不再分配路径缓冲。xlang 在 6f5692af1 同步快照。公开声明未变，未修改排除的扩展包。单独更新宿主后 JIT 通过，独立程序仍失败。重建编译器内置对象和资源后，两条路径全部通过。

- Windows x64 源码验证版通过 95 项。GCC、JIT、独立程序各通过 24 组普通保存和 12 组锁定保存。直接调用 XRT 的对照通过 20 组普通和 10 组锁定测试。语言层逐次注入分配故障，检查异常和目录，解锁后重新保存并读取。
- 安装版和源码验证版各有 28 项常规用例通过检查、JIT、独立编译和执行，含 18 个学习示例，输出一致。两版均通过 PyMongo 4.10.1 双向读写和 14 个日期向量。
- 安装版完整验收在第 87 项锁定保存处失败。独立复测也确认安装版生成的程序留下一个临时文件。保留原有发布程序和 SDK，等待配套更新后复验。Linux x64 本轮仅检查了 Bash 脚本语法。这一阶段使用合并下方编解码改进之前的 Windows 包。

[包测试补丁](../../dev/extlibs/bson-rollback/package.patch)修正了平台目录与综合示例路径。在仓库根目录执行 `pwsh -File release/win_x64/extlibs/bson/test/check.ps1`。默认验收要求通过锁定回滚。指定 `-Cli` 可检验独立的编译器目录。安装测试目录中 requirements-external.txt 的依赖后加 `-External` 可运行互操作对照。[逐项证据和输入摘要](../../dev/release-materials/provenance/extlib-maintenance-bson-rollback-20261227.json)。

### BSON 顺序编码与文档流检查

在上一批回滚测试之后，本地 Windows 包合入了映射顺序、数组与列表、帧检查三项改进。原生源码与[历史帧检查记录](../../dev/release-materials/provenance/bson-framing-20261204.json)的摘要一致。保留公开接口和 ABI，补充语言层对截断、尾字节、错误结束符和后续正常解码的检查。

- 字典按插入顺序编码。对 4096 个字段，旧包调用 4096 次按索引取值，新包使用一个游标顺序推进 4096 次。旧夹具按从头查找估算步数，当前 XRT 从较近的一端查找，修订后的夹具仅计 API 调用次数。
- 连续列表按索引顺序编码，稀疏列表拒绝。4096 项数组和列表分别减少 4096 次逐项引用保留，列表不再逐键查找，两种容器都写出相同的 39867 字节报文。
- 文档流在创建结果数组前检查外层长度、结束符和根文档数。故障注入下的帧检查由 3/10 提升到 10/10。100 万个空文档能进入解码分配阶段，超过一个就先报范围错误。此例用注入停止后续分配。
- Windows x64 本地包用源码验证版通过 113/113 项。安装版通过前 104 项，第 105 项仍复现锁定保存残留。两版另外逐项验证 30 个 XLang 和 3 个 C 用例，JIT 与独立程序输出一致。IDE 目录 14 项测试通过，公开命令未增删。Linux x64 仍待实际运行。

[本批补丁](../../dev/extlibs/bson-stream/package.patch)接在上一批包测试补丁之后。[逐项证据和输入摘要](../../dev/release-materials/provenance/extlib-maintenance-bson-stream-20261227.json)。

### Modbus TCP 帧与同步客户端

中央用例已修正 MBAP 长度，原帧作为反例保留。[运行包补丁](../../dev/extlibs/modbus/package.patch)按功能码检查请求范围和应答布局。先验证帧再创建返回对象，分配失败时回收整个结果。xlang 接口保持原样，直接调用 C 接口取得的字符串现在要用 `xrtFree` 释放。

安装版与源码测试版在 Windows x64 各通过 8 个 xlang 和 2 个 C 输入的 JIT 与独立程序。GCC 另行编译并执行 C 示例与原生测试。原实现接受的 8 个畸形帧现已拒绝。原生回归逐次核对 67 个分配失败点和 8 个成功路径的内存计数。

```powershell
python -B -X utf8 dev/extlibs/qualification/check_modbus.py
```

[回环测试](../../dev/extlibs/qualification/modbus_loopback.xl)只访问本机临时端口。每个运行模式建立 14 条连接，核对 18 次实际请求，覆盖分片、合法设备异常后复用、错配后中止、半关闭、总超时和重连。两版编译器共通过 72 次请求。Windows Clang 独立程序另通过 18 次。

普通运行包和可移植目录已逐文件比对。只更新两份锁文件中的 Modbus 指纹，未合并其他包的既有差异。默认 Clang 构建确认从可移植目录加载该包，Windows x64、Linux x64 和 Android ARM64 均通过边界用例与回环程序的编译、链接和目标架构检查。详见[Windows 与交叉构建记录](../../dev/release-materials/provenance/extlib-maintenance-modbus-20261227.json)。

[Linux 运行复验](../../dev/release-materials/provenance/extlib-maintenance-modbus-linux-20261227.json)使用项目的离线 Debian x64 环境，只启用虚拟机内部回环。先校验 669 个输入，再运行两个交叉编译产物。Linux 源码版编译器对回环、帧边界、分配失败和原生内存检查各执行一次 JIT 和一次独立程序。共核对 54 次回环请求，原生检查覆盖 67 个分配失败点。尚待 Android 实机、真实设备和长期负载验证。

### CBOR 和 MessagePack 的目录与互操作

[运行包补丁](../../dev/extlibs/cbor-msgpack/package.patch)修正旧版目录命令，保留编解码实现。普通包与可移植目录逐文件一致。两份 IDE 目录均匹配当前安装版的 `xl.exe`、`xl.dll` 和 `xlc.dll`。每包核对清单、源文件和 README 三份输入，命令目录各含包入口和 6 个函数。14 项目录测试通过，命令签名未变。

Windows 安装版在文档更新前后完整运行包内 `test/check.ps1`，CBOR 两次均通过 75 项，MessagePack 两次均通过 78 项。安装版和源码测试版分别对 CBOR 的 16 个输入和 MessagePack 的 18 个输入运行检查、JIT、构建及独立程序，输出一致。两包各含一个中央用例和一个运行示例，其余为学习示例。

在安装了两包各自 `test/requirements-external.txt` 的隔离环境中，从仓库根目录运行[双向互操作检查](../../dev/extlibs/qualification/check_cbor_msgpack.py)。

```powershell
python -B -X utf8 dev/extlibs/qualification/check_cbor_msgpack.py
```

Windows 两版均与 cbor2 6.1.5 和 msgpack 1.2.3 双向互读。C 和 xlang 的 JIT 与独立程序写出相同字节，再读取 Python 写出的 UTF-8、无符号整数、二进制、嵌套结构及时间值。

两个包的边界用例在 Windows x64、Linux x64、Android ARM64 三个目标均通过 Clang 链接和架构检查。Windows 和离线 Linux 已执行这些产物。Linux 客户机另用本机编译器分别运行边界与分配故障用例，4 组 JIT 和独立程序均通过。Linux 完整检测、Linux Python 互读和 Android 实机仍待验证。详见[逐包记录](../../dev/release-materials/provenance/extlib-maintenance-cbor-msgpack-20261227.json)。

### HCL 表达式边界和 INI 查询恢复

[运行包补丁](../../dev/extlibs/config-hcl-ini/queries-20261227/package.patch)包含实现、示例和回归测试。HCL 在引号外保留反斜杠，不再跳过括号、未闭合引号或换行。即使前面已经找到属性，也必须检查后文。故障注入分别检查有效标量解码、无效值产生的错误及可选源码位置。追加位置失败时仍须保留原有错误域和精确消息。

INI 的存在性查询、枚举和缺键默认值正常返回后会清除旧诊断。底层类型转换及生成转换诊断时的分配失败会传出内存错误。插值只为当前键数和深度上限中较小的数量分配帧，逻辑上仍按用户深度限制检查。两键配置在深度上限为 4294967295 时，拦截分配请求的探针记录从 4294967295 帧降为 2 帧，旧请求没有实际分配。回归同时覆盖 8192 层链、缺键和循环的区别。

在仓库根用 PowerShell 7 执行以下检查。

```powershell
pwsh -NoProfile -File release/win_x64/extlibs/hcl/test/check.ps1
pwsh -NoProfile -File release/win_x64/extlibs/ini/test/check.ps1
```

Windows 完整门禁通过。HCL 包含 77 个表达式用例、213 项标量检查和 39 个分配故障点。INI 通过 109 项。发行版与源码重建版各自对 HCL 的 24 个、INI 的 28 个输入运行检查、JIT、构建和独立程序，输出一致。IDE 目录 14 项测试通过，两个目录的编译器指纹与 49 项相关公开条目核对通过。INI 普通包、可移植副本和单包导出一致，两个用例通过 Android ARM64 链接与架构检查。详见[逐包记录](../../dev/release-materials/provenance/extlib-maintenance-config-hcl-ini-20261227.json)。

### HCL 和 INI 的 Linux x64 复验

离线 Debian 虚拟机执行 HCL 表达式边界、标量故障注入，INI 更新恢复、插值深度和拥有型返回值。五组 JIT 和本机构建的独立程序均与 Windows 输出一致，构建输入报告逐项核对。三个 Clang 交叉编译程序也通过。INI 的两个 C 测试经 Linux 本机 xl 构建执行，插值用例指定 256 层，通过 51 项检查，覆盖 3 个分配失败点。

首轮运行总状态为失败，保留了两项独立复查。精简客户机缺少 `/dev/fd`，Bash 在读取输入清单时退出。仅在客户机内补齐到 `/proc/self/fd` 的链接后，未改动的 HCL 诊断脚本验证了静默退出 37 和缺少编译器退出 127。另一次检查把 GCC 退出 0 时的列跟踪提示当成失败。按原选项复编四个 C 翻译单元，GCC 12.2 均无警告、无错误。该项只验证启用 ASan 和 UBSan 时的编译。

本次未定位更早的 HCL 静默退出，也未重现[历史 Windows GCC 故障和 WSL 中断](../../dev/extlib_blockers/ini_gcc_ice_20261028.md)。Linux 完整检测及 INI 的 Android 实机运行仍待验证。详见[三次客户机记录](../../dev/release-materials/provenance/extlib-maintenance-config-linux-20261227.json)。

### Aho-Corasick、Bloom 和 Argon2 的示例与平台验证

[运行包补丁](../../dev/extlibs/aho-bloom-lifetime/package.patch)修正分类目录下的 C 引用、Aho 的原生类型和两个包的退出清理声明。联合测试按各平台查找头文件及 `algo`、`crypto` 示例目录，沿用[已有联合夹具](../../dev/extlibs/qualification/argon2-plist-layout-20261205/README.md)的目录布局。Argon2 的实现未改。

Windows 下 Aho 的 46 项检查通过，其中 5 项按要求拒绝非法调用。Argon2 与 Bloom 联合检查 64 项通过。初次并发测试中线程用例和教程超时，保持原限时串行复验通过。两套编译器对 Aho 的 17 个、Bloom 的 16 个和 Argon2 的 6 个常规输入分别运行检查、JIT、构建和独立程序。Argon2 中央用例随机生成盐，按格式和内部断言验证。IDE 两份命令目录已同步，14 项目录测试通过。

Aho 的自动机复制模式，扫描器持有独立分块和自动机的原生引用，回调不存入句柄。Bloom 的普通和计数实例分别管理原生位表、计数表。声明仅限以上四个公开使用的句柄类型。保留[原始 Aho 顶层示例](../../dev/extlibs/qualification/aho-bloom/aho_top_level.xl)和[Bloom 顶层对照](../../dev/extlibs/qualification/aho-bloom/bloom_top_level.xl)。两例在安装版可即时运行，但独立程序打印完整输出后仍以 1 退出。发行示例在 main 内管理对象。支持析构声明的源码重建版为每包生成两项注册，两个用例在 JIT 和独立程序中各释放 3 个自动机、1 个扫描器、3 个普通筛选器和 3 个计数筛选器，各原生地址只释放一次。

在仓库根目录用 PowerShell 7 依次运行以下检查。最后一项的 `$sourceCli` 指向支持原生析构声明的源码版 xl.exe，使用其配套的运行库与编译环境。

```powershell
pwsh -NoProfile -File tools/check_extlib_aho.ps1
pwsh -NoProfile -File tools/check_extlib_argon2_bloom.ps1
python -B -X utf8 dev/extlibs/qualification/aho-bloom/check_lifetime.py --cli $sourceCli
```

离线 Linux x64 上，原 Aho 绑定在 `xac_create` 处出现声明冲突。将导出层的有符号和无符号参数、返回值对齐到绑定生成的 `long long` 与 `unsigned long long`，核心实现继续使用 XRT 类型。复验覆盖 42 项原型、两个访问权限负例、基础示例与边界用例的 JIT 和本机独立程序。Bloom 基础示例通过 JIT，Argon2 基础示例仅完成语言检查。两份 Linux 脚本均验证了输入收集与构建入口，完整检测仍待运行。详见[逐包证据](../../dev/release-materials/provenance/extlib-maintenance-aho-bloom-20261227.json)。

### 图像解码、缩放、写入与相似度

[运行包补丁](../../dev/extlibs/image-pipeline/package.patch)修正了 imagehash 找测试工具和样本的路径。原来从仓库根目录运行基础示例、相似度示例和分配故障测试都会报解码失败。现在从仓库根目录和 Windows 发布目录运行两个 XLang 示例都能得到预期输出。解码库的中央用例按平台选图，Linux 无需模拟 Windows 目录。私有构造器测试按退出码、源码位置和语义错误判断，只做编译检查。

[四库联测](../../dev/extlibs/qualification/image_pipeline.xl)自己生成带行填充的灰度图，验证最后一行没有填充时的编码、内存及中文路径解码、缩放前后的指纹、反色图的 64 位距离、错误行距不覆盖原文件、缺图失败后再次读取及清理。可在仓库根目录复验。

```powershell
$xl = 'release/win_x64/xl.exe'
$case = 'dev/extlibs/qualification/image_pipeline.xl'
& $xl run $case
& $xl build $case -o build/image_pipeline.exe
& ./build/image_pipeline.exe
```

Windows 安装版和隔离源码版均通过 20 个教学示例及四库联测的检查、JIT、独立构建与运行。缩放 43 项、写图 59 项、图像哈希 240 项符合预期，哈希含 6 个预期失败。解码库在隔离源码版通过 27 项，安装版通过其中 26 项，仍错误接受私有构造器。IDE 目录仅两份说明的来源变化，14 项测试通过。

离线 Linux x64 环境装入四个配套包后，通过中央用例、12 个包内用例、双语示例、四库联测 JIT 和本机构建。C 和 XLang 写出的 5 张图片逐字节相同。独立算法验证了 20 张图片的 60 个哈希值、20 个距离和 3 个破坏对照。该编译器仍接受解码库私有构造器。Linux 完整的 ASan 和 UBSan 测试待跑。

Clang 三平台各构建 3 个产物，Windows 和 Linux 实际运行通过，Android arm64 仅检查产物。解码、缩放和写图使用默认便携包，四库联测显式指定包含 imagehash 的扩展库目录。未替换已安装编译器。详见[逐包记录](../../dev/release-materials/provenance/extlib-maintenance-image-pipeline-20261227.json)。

### SQLite 文件恢复、诊断和独立程序

[Windows 写出复验](../../dev/extlibs/sqlite/pe-output.md)证实安装版 xlc.dll 遇到管道短写仍会把失败报为成功。源码修复在隔离编译器中生效，8 种故障下构建均返回 1，已有 EXE 保持不变。尚未替换发布编译器。不能由这个复现推断旧磁盘文件的截断原因。

[新增回归](../../dev/extlibs/qualification/sqlite_reopen.xl)在中文路径创建文件，写入超过浮点精确整数范围的行号、含 NUL 的文本和 BLOB，重复主键失败后回滚到保存点，重用语句并提交。重开时检查转换异常能释放内部语句，普通关闭报告忙，延迟关闭后已有语句能继续读完。回归已接入两端的 SQLite 验证脚本。[运行包补丁](../../dev/extlibs/sqlite-reopen/package.patch)修正现行示例入口并补充关闭语义，供应商源文件和公开接口不变。

Windows 安装版和隔离源码版各通过 86 项，含 44 个生成原型、45 个常量、149 个分配故障点、17 个独立产物完整性检查及 3 个截断对照。首次线程 JIT 超时，按原 120 秒上限单独复跑及后续整套检查通过。两套编译器各验证 44 个教学示例的检查、JIT、独立构建及运行，输出与示例预期相符。Clang 默认便携包在 Windows x64、Linux x64 和 Android arm64 构建成功，Windows 产物运行通过。开发和运行目录已同步，14 项 IDE 目录测试通过。

离线 Linux x64 实测 11 个 JIT 入口，包括事务和 WAL 的 C 与 XLang 示例。中央用例、文件锁、数据库重开、NUL 输入和 WAL 的 XLang 入口还通过本机独立构建与运行，按输入报告核对了包源码、SQLite 源码和产物摘要。模拟无输出退出 37 时，脚本保留正确的失败阶段、退出码和输入指纹。历史无诊断退出原因、当前 Linux 完整 ASan 和 UBSan 检测及 Android 设备运行仍待核实。详见[逐项记录](../../dev/release-materials/provenance/extlib-maintenance-sqlite-reopen-20261228.json)。

### pkcs 点分 OID 的错误诊断与运行库版本

八类非法输入会返回失败，但旧实现没有设置本次错误。清空错误和预置 I/O 错误两种状态下，内容编码、TLV 编码和包 C 接口共 48 项失败。
在项目锁定的 XRT 源码上应用[修复和底层测试](../../dev/extlibs/pkcs-oid/xrt-source.patch)，重新生成单头文件并核对公开声明。分隔符或首两段不合法时返回 `XERR_ARGUMENT`，合并子标识符溢出时返回 `XERR_RANGE`。保留合法无符号上界、内存错误和原有缓冲区。

[包补丁](../../dev/extlibs/pkcs-oid/package.patch)修正了平台和示例路径，增加错误类别、分配失败恢复及编译器内嵌运行库检查。Windows 隔离重建版通过 38 项包检查。GCC、`xl run` 与独立程序各通过 133 项 C 检查以及 19 个分配故障点。4 个教程在安装版、先前源码版和重建版的输出一致。

Linux x64 离线环境中，严格 GCC 及 ASan/UBSan 通过同一份 C 测试。6 个 XLang 入口通过 JIT 和独立运行。**现有 Windows 和 Linux 编译器的 C 直接运行及独立程序仍各失败 48 项**，只更新包文件无法替换已编译的 XRT。尚需重建交付工具链并在带 OpenSSL、xxd 的 Linux 环境运行完整门禁。升级 XRT 时需保留或重新验证本次修复。详见[逐项结果](../../dev/release-materials/provenance/extlib-maintenance-pkcs-oid-20261228.json)。

### RapidOCR 的 Windows x64 原生推理

原包 C 入口可以处理模型输出，完整推理依赖额外 DLL。现在有[桥接源码](../../dev/extlibs/rapidocr/files/native/provider.c)、[构建脚本](../../dev/extlibs/rapidocr/files/native/build.ps1)和[调用示例](../../dev/extlibs/rapidocr/files/examples/inference_c.c)。
在仓库根运行 `./release/win_x64/extlibs/rapidocr/native/build.ps1 -Output build/ocr/rapidocr_xlang.dll`，将 `RAPIDOCR_XLANG_DLL` 设为生成文件的绝对路径，然后从 `release/win_x64` 启动程序。使用相邻包的 OpenCV、ONNX Runtime 和原有模型。未设置桥接时仍可使用原有 XLang 默认路径。
用[还原脚本](../../dev/extlibs/rapidocr/stage.py)从改动前的包重放补丁和新增文件，18 个文件及最终整包指纹一致。

修复显式模型路径被忽略、参数修改未传给桥接、可视化只绘制前 16 个框以及无效框仍写文件的问题。Windows 压力门禁 52 项检查通过。真实模型验证包含空白图、缺图、缺模型、字典快照、同引擎复用、并行冷启动、输出独立释放和两种检测尺寸。4 个教程在两条路径的即时和独立运行输出一致。
本机运行目录下的 C 示例通过即时运行及独立编译，默认输出 `HELLO123`，示例配置分两行输出 `HELLO` 和 `123`。缺图返回 1 和明确诊断。

Linux C 检查通过，语言负例在合并门禁超时，单独复跑通过（600 秒上限）。 此桥接按框顺序识别，不提供词级框或分阶段计时。固定样图不能证明其他语料的识别率与长时间稳定性。详见[结果及输入指纹](../../dev/release-materials/provenance/extlib-maintenance-rapidocr-bridge-20261228.json)。

### DNS 名称边界与便携包

原脚本在仓库根拼错路径。只修正路径时旧测试全部通过，但 `a..` 仍被接受，253 字节的有效名称加根点则被拒绝。现在校验和编码共用一次检查，只去掉一个根点，并验证每个标签。新增 C 和 XLang 边界测试，覆盖 255 字节的编码上限、127 个单字节标签和过长输入。
从仓库根运行 `python dev/extlibs/qualification/dns_names.py`，用独立编码器核对 56,150 个输入。旧包有 275 处差异，修复后测试副本和实际安装包均为 0。Windows 已安装和重建的工具各通过 15 项检查，两个教程即时运行和独立运行输出一致。

[补丁](../../dev/extlibs/dns-limits/package.patch)在原包重放后与安装包逐字节一致，便携包和锁文件已同步。Clang 的 Windows x64 和 Linux x64 产物运行通过，Android ARM64 仅验证编译和链接。离线 Linux 虚拟机需配置本机名映射。同一产物在缺少映射时报解析失败，补齐后通过。
Linux x64 的 C 内存与未定义行为检查、即时运行及生成代码检查通过。模拟器内首个独立编译超过原脚本的 90 秒限制。保持包与工具不变，将单次编译上限放宽到 600 秒后单独复跑，4 个独立程序均通过。未测试公网解析或长期负载。详见[结果及输入指纹](../../dev/release-materials/provenance/extlib-maintenance-dns-limits-20261228.json)。

### SemVer 区间交集

旧实现给每个比较条件预留两个词元，`1 - *` 却需要三个。连续写 22 个这样的区间时，展开后只占 22 个条件，旧版的 64 个词元位置已不够。现在每个分支最多暂存 96 个词元，展开后的比较条件仍然最多 32 个，整个表达式仍限 511 字节。未改变公开接口。新增 C 和 XLang 回归，覆盖两端开放、单端开放、完整区间、并集和超限输入。

从仓库根运行 `python dev/extlibs/qualification/semver_ranges.py`。独立对照 11,147 组输入，旧实现误拒 1,055 组，修复后的测试包和安装包均无差异。另核对元数据的 4,707 个结果。7 个教程在修复前后均通过检查，即时运行与独立程序输出相同。
Windows 已安装工具和指定完整 TCC 头文件目录的重建工具各通过 60 项检查，包含 14 个独立程序。Linux x64 离线模拟器放宽编译和即时运行时限后通过 C 内存检查、14 条即时运行和 14 条独立运行路径。便携包用 Clang 构建，Windows 和 Linux x64 产物实跑通过，Android ARM64 仅编译链接。详见[变更补丁](../../dev/extlibs/semver-ranges/package.patch)和[输入及结果](../../dev/release-materials/provenance/extlib-maintenance-semver-ranges-20261228.json)。

### ANSI 假名列宽与平台测试入口

原包脚本按旧目录拼接路径，无法从平台发布目录运行。只修复路径时，两套 Windows 工具都通过原来的 43 项检查，但同一个假名 `が` 写成 `か` 加 U+3099 后，`displayWidth` 会从 2 列变成 4 列。现在 U+3099 和 U+309A 在东亚宽字符判断前按零列处理，U+309B 和 U+309C 两个占位形式仍各占两列。未改变导出接口。
从仓库根运行 `python dev/extlibs/qualification/ansi_kana.py`，根据本机 Unicode 15.0 数据生成 58 对规范等价写法，另测两个占位形式。普通和加粗文本合计每条路径 236 个宽度值，同时验证剥离样式能还原原文。原包即时运行和独立程序各错 116 项，修复后的测试包和安装包均为 0。

Windows 已安装和重建工具各通过 43 项检查。19 个教程前后输出一致。Linux x64 离线模拟器中，放宽编译与即时运行时限后，C 内存检查、并发与分配测试、30 个原型和 29 个文本所有权检查、9 条即时与 9 条独立路径通过。列宽仍为单行估算，未验证物理终端或全部字素簇。详见[补丁](../../dev/extlibs/ansi-kana/package.patch)和[结果及输入指纹](../../dev/release-materials/provenance/extlib-maintenance-ansi-kana-20261228.json)。

### Geohash 公开接口的网格回归

新增[网格用例](../../dev/extlibs/qualification/geohash_grid.xl)。从仓库根运行 `release/win_x64/xl.exe run dev/extlibs/qualification/geohash_grid.xl`，预期输出 `1056`。通过公开接口遍历一位和两位的全部 1,056 个格子，核对中心坐标和 4,224 次相邻格查询，其中 80 次应在极点边界抛出错误。另逐精度检查 1 至 12 位的东西经线环绕。现有实现通过，包内容未变。
Windows 安装版和重建工具各通过 57 项检查，两个教程即时和独立运行结果一致。Linux x64 模拟器放宽工具时限后通过完整包级脚本。两平台都用独立有理数参照核对了 GCC、直接运行的 C 和独立程序各自产生的 2,696 条记录。新用例经 Clang 编译后在 Windows、Linux x64 上实跑通过，Android ARM64 仅编译链接。高精度网格未穷举。详见[结果及输入指纹](../../dev/release-materials/provenance/extlib-maintenance-geohash-grid-20261228.json)。

### Linalg 二阶矩阵求逆

旧实现按行除以最大绝对值，同行元素的比值可能先下溢。矩阵 `[[2^900, 2^-400], [0, 2^-1000]]` 的逆矩阵右上角应为 `-2^-300`，原来返回 0。另一输入 `[[2^900, 0], [2^900, 2^-1000]]` 会误报奇异。现在分别保留四个元素的指数，计算行列式时对齐乘积，在输出时恢复量级。保留相对近奇异阈值，失败时不写输出参数。
修复了两个平台的脚本路径和公开 C 示例的相对引用，默认测试补入外推用例。只改路径时，旧实现仍能通过原 46 项检查。扩充后的有理数对照含 2,305 个矩阵，旧版失败 136 个，此次修复后没有失败。另以 Windows GCC 动态库运行[跨数量级对照](../../dev/extlibs/qualification/linalg_inverse.py)，10,014 个输入由 1,589 个失败降为 0，含 181 个结果溢出与 14 个奇异或近奇异输入。抽样误差不能外推为任意矩阵都能正确舍入。

Windows 安装版和重建版各通过 58 项检查，17 个教程的即时运行与独立程序输出一致。Linux x64 离线模拟器放宽工具时限，完成 C 内存与数值检查、13 个生成原型核对、2,305 个矩阵对照、三组双语示例和 14 条独立路径。详见[变更补丁](../../dev/extlibs/linalg-inverse/package.patch)与[结果及输入指纹](../../dev/release-materials/provenance/extlib-maintenance-linalg-inverse-20261228.json)。

### OpenCV 图像调用和独立程序

旧脚本在 `release/release` 下寻找运行目录。只改脚本路径后原有 25 项检查通过，但目录用例从仓库根目录启动时仍然读取旧的 PPM 路径。独立程序在没有额外 PATH 和 DLL 配置时也找不到当前平台的桥接库。现已修正测试路径和根目录下的默认加载，显式指定无效 DLL 时继续返回失败。

Windows 安装版、隔离安装版和重建工具各通过 35 项检查。测试在释放源图后按像素核对裁剪、旋转、颜色转换、归一化和 CHW 张量，并用中文路径写入 PNG 再读回。两个教程和仓库用例的即时运行、独立程序结果一致。完整范例支持传入图片，在隔离桌面用包内 PPM 验证通过。无参数仍走真实截图，该桌面报告 `BitBlt failed`，尚未复验可截图桌面。Linux x64 离线模拟器完成严格语法检查和缺失、残缺桥接库的 ASan/UBSan 负例，未运行图像后端。

详见[运行包和范例补丁](../../dev/extlibs/opencv-loader/package.patch)及[本地验证记录](../../dev/release-materials/provenance/extlib-maintenance-opencv-loader-20261228.json)。全量交付核对另报 `xl.exe` 与原索引不符，本次编译器与上批本地记录相同。

### ONNX Runtime 图像张量

原先设置无效的 `OPENCV_XLANG_DLL` 后，张量桥接仍会载入默认 DLL。即时运行与独立程序都能复现。两张图片的元素数相同但宽高不同时，批量转换按预期失败，随后传入合法图片虽能成功，`last_error()` 仍保留旧错误。此次修复这两条路径，检查批次元素总数能否由 C 接口表达，修正独立程序从仓库根目录启动时的默认 DLL 路径、模型路径和测试入口。

Windows 安装版、隔离安装版和重建工具各通过 38 项检查，包含显式桥接缺失和符号不完整、批量失败后重试，以及释放源图后使用 192×48 张量推理。真实分类模型输出两项非负值，和与 1 的误差小于 0.0001。两个版本的工具都通过 3 个教程、仓库用例和目录测试。范围为 Windows x64 CPU 调用层，未验证 GPU 或其他推理提供者。详见[补丁](../../dev/extlibs/onnxruntime-images/package.patch)和[复验记录](../../dev/release-materials/provenance/extlib-maintenance-onnxruntime-images-20261228.json)。

### DINOv3 和 XFeat 参数与结果生命周期

原来 DINOv3 接受超过 32 位上限的输入尺寸，XFeat 在两种线程数设置溢出时仍能打开会话。修复后，DINOv3 拒绝越界尺寸和非有限归一化参数，保留上一次有效设置。无输出时的仓库测试按公开约定捕获异常。XFeat 先校验参数，并在未能建立查询集时释放资源。两包同步修复独立程序加载路径。XRT 的 JSON 写入器改为内嵌核心结构后，12 条结果路径均减少一次分配。逐次注入故障直到首次成功，同时核对生成的 C 代码。

Windows 安装版、隔离副本和重建工具分别通过 DINOv3 的 23 项和 XFeat 的 30 项检查。两个教学模型分别验证三通道均值、9 点定位和预处理查询复用，6 个教程通过。另用[双工作线程用例](../../dev/extlibs/qualification/vision_parallel.xl)检验失败后重试和释放会话后读取结果，即时运行与独立程序各通过 13 次。本轮没有两种正式模型的权重，真实模型和持续负载仍待验证。

离线 Linux x64 两包的 C 内存检查与错误路径测试通过，XFeat 另跑独立程序。合并任务中附加的 ONNX 批量检查因重复定义宏构建失败，改为单独编译运行时对象后复测通过。没有在 Linux 验证图像推理。详见[补丁](../../dev/extlibs/dinov3-xfeat-guards/package.patch)和[复验记录](../../dev/release-materials/provenance/extlib-maintenance-dinov3-xfeat-guards-20261228.json)。

### Statistics 直方图分界与错误恢复

`statistics.histogram([0, 29, 100], 100)` 原先把 29 放进下标 28。区间跨过零时，略小于中点的负数也可能落到右箱。现在只在位置接近分界时，使用固定大小的栈空间精确比较输入的二进制浮点值与分界。相等归右箱，最大值仍在最后一箱。对公开 C 接口运行[分数对照](../../dev/extlibs/qualification/statistics_histogram.py)，24,709 组输入的错分从 2,638 组降至 0。覆盖次正规数、极大数、分界和相邻可表示数。

原有 XLang 测试把异常对象分配也算成了输入分配。保留 C 层的提前拒绝检查，在 XLang 逐点注入故障，核对参数异常、内存异常和下一次合法调用。Windows 安装版、隔离副本与重建工具分别通过 96 项检查。两版工具的 18 个教程逐一核对了即时运行与独立程序输出。离线 Linux x64 初次镜像缺头文件，补齐后前 23 步通过，包含 C 内存检查、平移和调和平均数对照。Linux 全量验收另记。详见[补丁](../../dev/extlibs/statistics-histogram/package.patch)和[复验记录](../../dev/release-materials/provenance/extlib-maintenance-statistics-histogram-20261228.json)。

### Diff 逐次分配失败与中文行比较

原有 XLang 用例只检查首次分配失败和首次成功。现在对空输入、单行替换分别调用 `lines` 和 `stats`，覆盖 19 个失败点。每次清除故障后立即重试并核对完整输出。补测了中文、空行和混合换行，验证内嵌 NUL 引发异常后仍能读取旧结果，并固定平局顺序。修正资源说明，明确只保留一行长度，只有输出行差异时才另存回溯方向。生产代码和接口未改。

Windows 安装版、隔离副本和重建工具各通过 57 项检查，包含 9 份独立程序和 4 项反例。1,691 组独立对照在 GCC、恒定哈希、即时运行和独立程序下各通过 5,073 项断言。两版工具的两个教程均已逐字核对，保留未修改行的前导空格。重建工具单跑教程时需指定配套 TCC 头文件。Linux x64 已核对编译器与清单宏编译，全量另验。详见[补丁](../../dev/extlibs/diff-results/package.patch)和[复验记录](../../dev/release-materials/provenance/extlib-maintenance-diff-results-20261228.json)。

### Statistics 和 Diff 便携包

Windows 普通运行目录修复后，默认 Clang 构建仍选中了旧的便携包。使用[同一份双库用例](../../dev/extlibs/qualification/statistics_diff.xl)，旧便携产物在 29 的分箱检查处失败。同步包和锁记录后，核对两份离线组装结果、安装内容以及构建计划中的包路径。默认即时运行与独立程序通过，Clang 的 Windows x64 和 Linux x64 产物均已执行通过，Android ARM64 仅验证编译链接。

本机工具链锁文件还列有已删除的独立 `mqtt` 和 `redis`，没有其他包依赖这两条记录。按[原移除记录](../../dev/release-materials/provenance/mqtt-redis-retirement-20261226.json)比对已安装替代包的摘要后，修正本机锁文件的名称和元数据。未改 XRT 包文件。仓库的便携锁仅更新 Statistics 和 Diff 两项。详见[复验记录](../../dev/release-materials/provenance/extlib-maintenance-statistics-diff-portable-20261228.json)。

### Statistics 和 Diff 的 Linux 分段复验

离线 Linux x64 首轮进程在完成报告前中断，Statistics 留下 67 项成功记录，Diff 留下 53 项符合预期的记录。第二次用同一组输入重跑交界处和剩余用例。两段使用相同的工具、包文件和测试脚本摘要。第二段运行前后分别核对了 703 和 689 份输入。模拟器内延长命令时限，未改包内默认值。

Statistics 前 60 步涵盖 C 内存检查、数值对照和 8 份独立 C 程序。后 36 步重跑全部 12 个语言用例的即时运行、编译和执行。Diff 重跑最后 4 份独立程序的构建与执行，扣除重复项后覆盖 57 步，另核对两个教程在两种模式下的完整输出。以上为分段覆盖，首轮没有整体退出码。详见[分段复验记录](../../dev/release-materials/provenance/extlib-maintenance-statistics-diff-linux-20261228.json)。

### Barcode 的 SVG 输出与解码复验

[补丁](../../dev/extlibs/barcode-svg/package.patch)按黑条数和最右坐标预留输出，直接写入一次分配的字符串。[对照用例](../../dev/extlibs/qualification/barcode_svg.c)覆盖 12 个输入和 121 种尺寸组合，1,452 份 SVG 与旧版逐字节相同。逐个注入分配失败并重试，分配次数从每份 4 至 7 次降到 1 次。补齐 C 边界用例的直接运行与独立编译路径。

[复验记录](../../dev/release-materials/provenance/extlib-maintenance-barcode-svg-20261228.json)包含 Windows 安装版与重编版、Linux x64 虚拟机的 JIT、独立程序、3 个教程及 IDE 目录校验。用 ZXing-C++ 读回 24 组 EAN-13 和 UPC-A 的 SVG 扫描线，并比对教程实际写出的文件。没有测试打印质量或实体扫码设备。

### Cli 的选项声明与帮助文本

[补丁](../../dev/extlibs/cli-usage/package.patch)拒绝名称里的 U+061C 方向标记，普通阿拉伯文和中文名称、含标记的选项值仍按原文处理。生成帮助文本时用空参数调用同一个解析器，代价是构造一次临时解析结果。别名冲突、无效名称、未声明的默认项都会触发 `ValueError`。[回归用例](../../test/cases/extlib_cli.xl)在旧版直接运行和独立程序中都能复现错误。

[Windows 复验记录](../../dev/release-materials/provenance/extlib-maintenance-cli-usage-20261228.json)覆盖安装版和重编版的 67 项检查、11 份独立程序与 12 个教程。核对 48 个标志查询场景、83 个分配失败点、36 种默认值组合、882 个失败点及恢复行为。两份 IDE 目录已同步，Linux x64 的宿主参数和完整测试另行复验。

### Color 的色相转换与通道舍入

[补丁](../../dev/extlibs/color-hue/package.patch)改为按角度插值，负色相通过交换绿蓝通道处理。210° 的 HSL 现在得到 `#0080FF`。[整数对照](../../dev/extlibs/qualification/color_hue.py)对 −360° 至 360° 每半度取样，两个模型共 72,050 组，旧版的 234 组 HSV 和 302 组 HSL 偏差全部消除。精确结论限于这组输入，保留原有 26,552 组参照及其容差。

[复验记录](../../dev/release-materials/provenance/extlib-maintenance-color-hue-20261228.json)保留两次工具配置失败。Windows 安装版及分开配置 TCC 后端与公开宿主 DLL 的重编版均通过 55 项，另核对 13 个教程。同步公共包和两份锁文件，Clang 生成的 Windows、Linux x64 程序均已运行，Android arm64 仅编译。Linux 完整包级测试另行复验。

### Clipboard 的文本错误、格式名和测试隔离

[补丁](../../dev/extlibs/clipboard-errors/package.patch)修正读取 Unicode 文本和注册格式名时的内存错误分类。新增用例区分合法空串和转换失败，检查拒绝无效 UTF-8 后保留原文、分配失败后的重试及 5 个显示格式名。对照两套 SDK 的 22 个标准格式名，未知编号 143 仍返回 `FORMAT_143`。

[Windows x64 复验记录](../../dev/release-materials/provenance/extlib-maintenance-clipboard-errors-20261228.json)保留旧用例在并行运行时出现的剪贴板串扰。测试改用独占窗口站后，两套工具并行和安装后复测均通过 54 项，含 11 份独立程序、26 个生成声明和重复上下文回收。另核对教程和格式名的 JIT、独立程序输出。未接触交互桌面的剪贴板，未另用普通用户帐户复测。

### EPUB 的正文换行与章节读回

[补丁](../../dev/extlibs/epub-lines/package.patch)让正文接受 LF、CRLF 和单独的 CR。原先混用这些行尾会触发章节错误，独立程序测试还可能因删除未生成的文件而掩盖原始错误。现在只在成功创建测试书后清理文件，元数据和章节标题内的空白保持原样。

[独立用例](../../dev/extlibs/qualification/epub_lines.py)在四个分隔位置遍历 81 种组合。Python 逐项核对 ZIP 条目、CRC 及 XHTML 的标题、段落、转义文本。固定修改时间后，JIT 和独立程序生成的 43,334 字节文件完全相同。[Windows 复验记录](../../dev/release-materials/provenance/extlib-maintenance-epub-lines-20261228.json)覆盖安装版与重编版的 31 项检查、7 份独立程序及 2 个教程。Linux 完整测试另行复验。

### Cli 和 Color 的 Linux x64 复验

[复验记录](../../dev/release-materials/provenance/extlib-maintenance-cli-color-linux-20261228.json)逐项核对与 Windows 相同的扩展库源码和用例。在离线 Linux x64 虚拟机中，Cli 通过 66 步，含 11 份独立程序、参数投影、宿主参数和分配失败恢复。另核对 12 个教程的直接运行与独立程序输出。

Color 的内存和未定义行为检查、8 次直接运行、8 份独立程序及 13 个教程通过。原有 26,552 组参照和新增 72,050 组整数对照均通过。再次运行跨平台包编译的 Linux 程序，结果一致。两包测试前后分别复核 699 和 700 份输入。

### Graph 的最少边路径

[补丁](../../dev/extlibs/graph-bfs/package.patch)保留整张图和端点的校验，起终点相同就返回单节点路径，其余查询在终点首次入队时停止搜索。[长链对照](../../dev/extlibs/qualification/graph_walk.c)在 4,096 个节点上检查路径中的每个名称。查询自身、相邻节点和中点时，展开节点数分别由 4,096 降到 0、1 和 2,048。完整 BFS 仍展开 4,096 个节点。该计数不含建图，不能直接换算成耗时。

[Windows 复验记录](../../dev/release-materials/provenance/extlib-maintenance-graph-bfs-20261228.json)包含 80 项检查、11 份独立程序、8 个教程和 218 个分配失败点。27,776 条顺序记录与 3,072 条加权记录均与旧版逐字节一致。另测等长路径选择、非法尾行和完整遍历。Linux x64 另行复验。

### EPUB 的 Linux x64 复验

[复验记录](../../dev/release-materials/provenance/extlib-maintenance-epub-linux-20261228.json)核对了离线 Linux x64 虚拟机中的 686 份输入。C 内存与未定义行为检查、7 次直接运行、7 份独立程序、2 个教程和外部 ZIP/XML 校验通过。

另用独立解析器验证 81 种换行组合。测试书与 Windows 结果逐字节一致，未验证实体阅读器。

### Windows UI Automation 与 Ui.auto

[复验记录](../../dev/release-materials/provenance/extlib-maintenance-uia-events-20261228.json)和[补丁](../../dev/extlibs/uia-events/package.patch)覆盖两个包及两个迁移后的 C 范例。门禁分开处理诊断和标准输出，仍拒绝非零退出。条件值直接初始化后，重建工具链也能链接。

活动句柄或尚未返回的轮询仍阻止关闭。退订后仅等待未释放的回调引用，约 500 毫秒超时后可在原线程重试。只读查找遇到 0x80010012 时在原等待期限内重试，定位器完整扫描未找到目标时重新枚举一次。没有重放输入或点击。受控回归覆盖延迟释放、零等待、持续断开、内存不足和控件暂时缺失。

Windows 严格 C、JIT、独立程序、跨进程编辑和截图像素检查通过，两个工具链各通过 6 个教程。一次 C 范例退出为零但输出为空，门禁拒绝后多次复验通过，原因未定。保留 libpng 诊断，第三方应用兼容性及长时压力另验。

### JSON Patch 覆盖根值

[复验记录](../../dev/release-materials/provenance/extlib-maintenance-json-patch-root-20261228.json)和[补丁](../../dev/extlibs/json-patch-root/package.patch)覆盖桌面包及同源跨平台包。首条操作直接添加、替换或删除根值时跳过旧文档的深复制。空补丁仍返回独立副本。新增根值更新后继续修改、含转义与 NUL 的键、后续断言失败和回滚测试。

48 个所有权用例的结果均正确，超出复制次数预期的用例从 12 个降至零。另验证 24 条分配失败路径。Windows 已安装和重建工具链、离线 Linux x64 各通过 96 项和 14 个教程。三种执行方式分别对照 5,808 个条件判断、2,325 个合并用例和 3 个负对照。Clang 的 Windows、Linux 独立程序运行通过，Android arm64 只验证构建。

### FIX 单缓冲构帧

[补丁](../../dev/extlibs/fix-frame/package.patch)在写完 BeginString 和正文后插入实际 BodyLength，校验和仍按完整帧前缀计算。TCC 测试对同一心跳报文记录的缓冲区创建次数从 2 次减到 1 次。插入长度时可能移动正文或扩容。

[Windows 复验](../../dev/release-materials/provenance/extlib-maintenance-fix-frame-20261229.json)核对 16 MiB 上下各一字节和恰好达到上限的三种情况，覆盖长度进位、输入释放、独立校验和及内存不足恢复。已安装和重建工具链各通过 80 项、17 份独立程序和 12 个教程。范围限于报文编解码。

### Terraform 状态序列号

原来直接读取负序列号会得到负整数。现在 C 接口返回 -1 并设置 XERR_VALUE，xlang 抛出 ValueError。回归用例检查异常后重新读取零和 64 位正整数上限，使用仓库里的合成数据。

[补丁](../../dev/extlibs/terraform-serial/package.patch)在原包重放后与本机安装副本一致。重建工具和本机安装工具各通过 28 项 Windows 检查，4 个教程按示例参数运行。额外模拟写报告失败，确认临时目录仍会删除。[验证记录](../../dev/release-materials/provenance/extlib-maintenance-terraform-serial-20261229.json)

### 日历与名片的末行解析

旧版把没有配对 LF 的末尾 CR 当作换行，甚至接受换行后多余的 CR。两个解析器现在只从 CRLF 中移除 CR。C 和 xlang 回归用例同时验证无末尾换行、LF、CRLF 三种正常输入。Windows 安装版和重建版分别通过日历 81 项、名片 74 项检查，20 个教程的即时与独立运行输出一致。

[双库补丁](../../dev/extlibs/ical-vcard-cr/package.patch)已在原包重放，两份锁文件分别组装后与普通包和便携包一致。Clang 使用便携包，Windows x64 实测通过，Linux x64 和 Android ARM64 仅编译链接。另在离线 Linux x64 环境通过名片的 74 项检查，包含地址和未定义行为检查。4 个名片教程的即时和独立输出也已核对。

日历脚本在成功和失败时都移除编译目录。名片脚本默认只写简报，指定输出目录时只保留 results.json。旧编译时限下日历的 XRT 编译超时，仅将这一项放宽到 600 秒并复跑。详见[验证记录](../../dev/release-materials/provenance/extlib-maintenance-ical-vcard-cr-20261229.json)。

### Sitemap 地址长度与空字段

解析器按 XML 解码后的字符累计地址长度。第 2,048 个字符立即触发范围错误，过长的文本块不会追加到字段缓冲区。新增跨实体、CDATA 和四字节字符的用例。生成时保留显式提供的空字符串，省略未提供的字段。

Windows 安装版和重建版分别通过 74 项检查，包含 15 个独立程序。12 个教程的即时和独立运行输出一致。旧便携包丢失空字段，在 Clang 独立程序上复现。应用[补丁](../../dev/extlibs/sitemap-fields/package.patch)并重建两份锁记录后，Windows 独立程序通过，Linux x64 与 Android ARM64 完成编译链接。验证目录在失败时也清理。[验证记录](../../dev/release-materials/provenance/extlib-maintenance-sitemap-fields-20261229.json)

### Sysinfo 的内存可用量读取

Linux 逐行读取内存统计时，内嵌的零字节曾掩盖字段尾部的无效内容，也可能让上一行吞掉下一行。现在按物理行读取并限制缓冲区大小，遇到损坏的目标值按不可用处理，无关行不影响后续记录。[补丁](../../dev/extlibs/sysinfo-meminfo/package.patch)同时修正了验证失败时的目录清理。

Windows 上抽取 Linux 读取逻辑和查询函数，以二进制文件和固定页参数运行 27 个样例，失败断言由 5 个降为 0。安装版和重建版各通过 49 项 Windows 检查，包含 10 个独立程序，教程的即时和独立输出一致。Linux 原生验证单列。[验证记录](../../dev/release-materials/provenance/extlib-maintenance-sysinfo-meminfo-20261229.json)

### iCalendar 测试程序的编译开销

Linux 复验在编译测试用 XRT 时耗尽 1,536 MiB 虚拟机的内存。原来启用了所有 XRT 模块，[补丁](../../dev/extlibs/ical-test-runtime/package.patch)改为清单声明的三个模块，加上文件输出和内存故障注入。扩展库的公开接口和运行路径保持不变。

候选包和安装包在 Windows 上分别通过相同的 81 项检查。两份锁文件都通过独立组装。记录中列出单次编译耗时，机器负载不固定。Linux 复验同时调整了虚拟机内存，不能将差异完全归因于模块裁剪。[验证记录](../../dev/release-materials/provenance/extlib-maintenance-ical-test-runtime-20261229.json)

### FIX 和 Terraform State 的 Linux 复验

两库在离线 Linux x64 虚拟机上通过了 C 内存检查和 C、XLang 输出比对。FIX 通过 84 个阶段，包含独立报文校验，12 个教程的即时和独立输出一致。Terraform State 通过负序列号等边界检查，4 个教程用同一份本地状态文件验证。

两组分别核对 704 和 687 个输入，验证前后哈希一致。虚拟机使用软件模拟，放宽了进程超时，未改动库的源代码。结果适用于记录中的 SDK 和扩展包。[验证记录](../../dev/release-materials/provenance/extlib-maintenance-fix-terraform-linux-20261229.json)

### Plist 的 XML 键和标量

原解析器拼接节点文本时，可能把非法嵌套的标签当成普通文本接受。现在先检查子元素，再读取字典键、字符串、数字、数据和日期。CDATA 和字符引用仍然有效。旧便携包也复现了错误。[补丁](../../dev/extlibs/plist-xml-leaves/package.patch)同步更新验证脚本，失败时也清理工作目录。

Windows 重建版通过 587 项检查，包含 356 次 C 冷启动、即时和独立程序各 87 次冷启动，以及与 Python plistlib 的双向读写检查。两套编译器都通过 2 个教程。便携包用 Clang 构建，Windows 实际运行通过，Linux x64 与 Android ARM64 完成链接。安装版全量复验和 Linux 运行结果另记。[验证记录](../../dev/release-materials/provenance/extlib-maintenance-plist-xml-leaves-20261229.json)

### 串口回环和验证目录

[Windows 串口检查](../../tools/check_extlib_serial.ps1)按搜索顺序选择第一个 GCC，使用仓库的进程超时和清理工具。失败测试用两个同名程序复现了路径拼接错误。修复后第一个程序返回了预期的失败码，工作目录立即删除，旁边预先放置的文件保持不变。指定的父目录可以包含空格。

Windows 安装版和重建版各通过 37 项检查，包含 2 个预期拒绝的输入。12 个回环教程的即时和独立输出都符合预期。Linux 伪终端和实体串口单独验证。[验证记录](../../dev/release-materials/provenance/extlib-maintenance-serial-guard-20261229.json)

### Procps 进程退出和内存统计

Windows 内核可能在进程退出后继续保留可查询的对象。查询其他进程的工作集时，现在按进程快照确认其仍然存在。对照测试只禁用测试进程自身的特权，检查查询权限、32 次查询的句柄数，以及子进程以 0 和 259 退出后仍有句柄的情况。快照之后进程仍可能退出。

Linux 读取器拒绝换行后多出的内容，保留零 RSS 和没有尾换行的合法输入。Windows 主机模拟读取时复现的三个错误现已消除。两版编译器各通过 37 项检查、6 个独立程序和 2 个教程。验证脚本在失败时也清理工作目录。[补丁](../../dev/extlibs/procps-statm/package.patch)和[验证记录](../../dev/release-materials/provenance/extlib-maintenance-procps-statm-20261229.json)

### Graph 的 Linux 最少边路径验证

Linux x64 离线环境通过 71 个阶段和 8 个教程。独立程序生成的有序图记录和加权结果与 Windows 的文件哈希逐项一致。宿主程序分别链接了两份运行库。

在 4,096 个顶点的链上，到编号 0、1、2,048 和 4,095 的路径分别展开 0、1、2,048 和 4,095 个顶点，完整遍历仍展开 4,096 个。计数仅针对这条链。验证前后 709 个输入哈希一致。[验证记录](../../dev/release-materials/provenance/extlib-maintenance-graph-linux-20261229.json)

### OP 延时上限

毫秒值超过可用无符号 64 位整数表示的微秒范围时，旧实现仍会调用底层睡眠函数。原测试等待 480 秒后超时。[补丁](../../dev/extlibs/op-delay/package.patch)在调用睡眠前检查上限，保留负数错误、零等待和正常调用语义。记录参数的替代函数验证了最后一个允许值与第一个超限值，避免实际执行极长等待。

[限时验证脚本](../../tools/check_extlib_op_delay.ps1)通过 C、即时和独立程序验证超限错误及后续恢复。另核对随机区间、未绑定上下文、屏幕尺寸和 4 个基础教程。其余插件接口与硬件兼容性另验。[验证记录](../../dev/release-materials/provenance/extlib-maintenance-op-delay-20261229.json)

### TOTP 测试目录回收

Windows 的每个验证步骤使用有超时限制的独立进程。报告记录输入哈希、阶段名和退出状态，省略程序标准输出。Windows 和 Linux 脚本在成功或失败后都会清除本次工作目录。计算逻辑和公开接口保持不变。

两套 Windows 编译器各通过 26 项检查、6 个独立程序和 3 个公开测试向量教程。模拟编译失败后已确认工作目录删除、报告可读。Linux 原生验证另记。[补丁](../../dev/extlibs/totp-guard/package.patch)和[验证记录](../../dev/release-materials/provenance/extlib-maintenance-totp-guard-20261229.json)

### Plist 安装版全量复验

Windows 安装版通过 585 项，重建版通过 587 项。两次运行中，C 冷启动测试都从预算 0 连续递增到第一次不再注入故障。第 6 组分别停在 14 和 15，第 10 组分别停在 15 和 16，其余 9 组一致。

两版各完成 87 次即时执行和 87 次独立程序冷启动，其余 57 项检查逐项一致。未推断分配次数不同的原因。[验证记录](../../dev/release-materials/provenance/extlib-maintenance-plist-windows-20261229.json)

### 顶层原生对象退出与临时目录清理

安装版复验 26 个包。46 项均能即时运行和编译，独立程序的标准输出也逐项一致。32 个包内顶层用例和 5 个最小复现仍在退出时返回 1，9 个对照正常。检查脚本按预期报告失败。

每个用例在独立临时目录中生成程序，离开该用例即回收。复验后确认 46 个目录及隔离运行环境均已删除。重复运行、失败、中断和报告写入失败的 4 项回归通过，既有同名资料保持不变。[验证记录](../../dev/release-materials/provenance/extlib-maintenance-native-retirement-cleanup-20261229.json)

### Mobile 资源名称和桌面宿主

资源目录不存在时仍校验完整名称。对旧版复现了非法后缀被当成文件缺失的问题，修复后 3 个非法后缀均被拒绝，合法的缺失路径仍返回空串。Windows 安装版和重建版通过即时检查和两个独立程序。Linux x64 运行交叉编译的两个程序，资源包含中文路径、表情字符和读取上限检查。

桌面 JVM 运行实际 Activity 和 JNI 桥，模拟系统调用，覆盖权限、文档选择、取消、事件溢出和重建。IDE 检查通过 14 项。旧 Linux SDK 即时执行仍无法识别 app，Android 真机行为待验。[验证记录](../../dev/release-materials/provenance/extlib-maintenance-mobile-resources-20261229.json)

### 私有构造器检查的临时目录

Windows 安装版检查 8 个库和本地夹具共 24 项。10 个正常用例通过。9 个包内负例应报告 14 处私有调用，另有 5 个本地负例，安装版仍错误接受全部负例。未执行任何负例。

脚本使用系统临时目录，每个用例结束即删除编译中间文件和可选的类型化 IR。3 个模拟检查覆盖逐项清理、缺少诊断以及写入中断。安装版实测后工作目录为空。[验证记录](../../dev/release-materials/provenance/extlib-maintenance-constructor-workspaces-20261229.json)

### Mobile 包管理和打包验收

三个 SDK 目标均通过离线添加、锁定恢复和项目检查，重复运行的锁文件摘要相同。Windows 实跑两个独立程序，Linux x64 复核交叉编译和二进制格式。Android arm64 的资源与文档选择 APK 均通过 v2、v3 签名、清单、原生入口和 DEX 检查，中文资源内容及索引一致。未实测 Android 设备。

早期加包和 Linux 项目检查分别超时一次，原因未确定。脚本按检查项隔离缓存和临时文件，五项同批复验通过，仅留下 JSON 摘要。7 个回归测试通过，另用持有文件的子进程验证了 Windows 超时清理。[验证记录](../../dev/release-materials/provenance/extlib-maintenance-mobile-acceptance-20261229.json)

### Serial 的 Linux 伪终端验证

Linux x64 离线虚拟机通过串口库的 C 内存检查、分配故障检查、伪终端收发和 C、XLang 示例。7 个 XLang 用例和 12 个回环教程均通过即时执行和独立程序检查。验证前后 707 个输入的哈希一致。

该虚拟机还运行了独立的 mobile 导入测试。旧 SDK 无法识别 app，合并任务返回 1。串口任务单独返回成功。伪终端未覆盖真实串口硬件和驱动。[验证记录](../../dev/release-materials/provenance/extlib-maintenance-serial-linux-20261229.json)

### Sitemap 的测试运行时

Linux 首次复验在第 6 阶段编译测试运行时时超时。原来编译全部 XRT 模块，现在仅选择 sitemap、xml.sax、_expat 清单依赖和内存故障注入，共 10 个模块。[补丁](../../dev/extlibs/sitemap-test-runtime/package.patch)只改变测试程序。

Windows 候选包和安装包各通过相同的 74 项检查，两份锁文件均完成隔离组装。测试运行时单次编译耗时由 215.9 秒变为 21.6 秒和 37.1 秒，负载随时间变化。Linux 沿用原脚本与超时设置，765 个输入中仅测试运行时有变，已通过原超时阶段。[验证记录](../../dev/release-materials/provenance/extlib-maintenance-sitemap-test-runtime-20261229.json)

### 双语范例、EPUB 和原生测试的目录回收

Windows 下，EPUB 的 81 种换行组合生成相同的 43,334 字节文件，与上次记录的摘要一致。Argon2 的 PHC 检查覆盖 26 个分配故障点。Plist 通过 142 个分配故障点、48 个限制、36 个畸形输入及并发错误检查。验证结束后只剩预置的保留文件。

Linux 双语脚本按范例逐个释放程序和中间文件，只保留指定的 JSON 报告。5 个工作目录回归测试通过。20 个包的 Linux 实际运行另行记录。[验证记录](../../dev/release-materials/provenance/extlib-maintenance-example-workspaces-20261229.json)

### HTTP 兼容包和火山引擎示例的临时文件清理

五个验证入口改用临时目录。各用例分别存放编译文件、即时运行和独立程序的测试数据，用例结束即清理。并行同名、提前返回、中断、超时和平台默认路径这 5 项回归通过。Windows x64 上还复验了 10 个兼容包的 25 个用例、5 个资源释放用例及 11 个火山引擎用例。41 项的检查、即时运行、构建与独立程序全部通过。

本地 HTTPS 回环在即时模式运行一次，独立程序连续运行五次，每次核对 12 次交互。临时目录在所有入口退出时均已清空。未连接真实服务，也未进行持续负载测试。[验证记录](../../dev/release-materials/provenance/extlib-maintenance-http-workspaces-20261229.json)

### 五个扩展库的 Linux 全量复验

Linux x64 上，sysinfo、procps、totp、ical 和 sitemap 均通过原生内存检查、包级测试及编译失败后的目录清理检查。34 个教程分别以即时模式和独立程序运行，逐项符合预期。sysinfo 核对 11 个 C 接口声明，procps 验证真实进程名和无效 UTF-8，totp 验证多线程和分配失败路径。

ical 通过 78 个阶段，覆盖 147 组有效折行、140 组无效折行和 236 个内存分配失败点。sitemap 通过 74 个阶段，包含独立 XML 校验和 40 组换行用例。三次离线验证分别复核 738、718、765 个输入，所有临时镜像均已回收。[验证记录](../../dev/release-materials/provenance/extlib-maintenance-five-linux-20261229.json)

### Linux 文件正文接口的整数类型

xhttp.body_file 在 Linux x64 上通过静态检查，随后在即时运行和构建时因原生声明冲突失败。C 入口的三个参数现与 XLang 的 c_ulonglong 一致，内部计数和公开调用方式不变。[声明对照](../../dev/extlibs/qualification/http_file_abi.h)用 Linux 目标的 Clang 拒绝了原实现，接受了修正版本。按原有正文所有权补丁之后的包内容应用[本次补丁](../../dev/extlibs/http-file-abi/package.patch)。

Windows 和离线 Linux x64 均通过 3 个文件正文用例、3 个所有权用例，涵盖区间读取、提前退出和未交付数据的释放。Linux 首轮另有 8 个兼容包通过 17 项和 2 个协议所有权用例。该轮联合导入、客户端及火山引擎用例因依赖平台不符失败，单独跟踪。[验证记录](../../dev/release-materials/provenance/extlib-maintenance-http-file-abi-20261229.json)

### 数组比较与 XML 验证的退出处理

数组比较和 XML 正例逐个使用独立临时目录。并行同名、构建失败、即时运行超时、访问检查失败、正常退出和中断这 6 项清理回归通过。比较用例的即时模式失败后继续检查独立程序，最后汇总全部结果。实际验证退出后，两个入口的临时目录均已清空。

Windows 安装版通过 13 项编译检查和构建，8 项输出一致。原生数组、原生数组的值域、字典、金额分摊和命令行拆分这 5 项在两种执行路径下均触发断言。XML 临时副本的 8 个访问负例中，安装版错误接受了 4 个构造调用。脚本已在正例运行前停止，负例只做静态检查。[验证记录](../../dev/release-materials/provenance/extlib-maintenance-mixed-xml-workspaces-20261229.json)

### 金额和命令行拆分测试的失败清理

money、shellwords 的 Windows 与 Linux 检查在退出时清理独占目录。Windows 可用 -WorkRoot 指定父目录，默认使用系统临时目录。报告保存在工作目录旁。验证了两个库的安装副本和隔离副本，编译器报错及语言断言失败后都没有遗留子目录，相邻文件未被改动。两个便携包均按更新的清单重新组装核对。

修复了 money 独立示例脚本的旧路径，C 和 XLang 输出一致。Windows 安装版仍在金额分摊恢复后的比较断言处失败。shellwords 执行 81 项，分配恢复和拆分比较各在两种执行模式下失败。原断言保持不变。[验证记录](../../dev/release-materials/provenance/extlib-maintenance-money-shell-cleanup-20261229.json)

### 旧版 HTTP 客户端头文件兼容

离线 Linux 运行旧版客户端时找不到 xhttp_package.h。客户端改用两套基础包均提供的 xlang_xhttp.h。新的[编译检查](../../dev/extlibs/qualification/check_http_client_headers.py)在临时目录去掉旧头文件，确认基础包保留旧文件时也能发现回归。基础包未改动。

Windows 仅使用各依赖清单声明的模块，分别用两套头文件检查了 11 个源文件和 1 个缓冲区测试。请求、交换、传输、回环 4 项均通过语言检查、JIT、独立构建和运行。Linux 运行结果另行复核。[验证记录](../../dev/release-materials/provenance/extlib-maintenance-http-client-header-20261229.json)

### Netrc、TOML 验证和便携包

两个包的验证脚本在成功或失败后均清理工作目录，保留外部报告。Netrc 在 Windows 安装版与离线 Linux x64 各通过 94 项，Linux 还覆盖原生内存检查。Windows 的 TOML 安装包复验两次在不同编译步骤超时。在副本中只把单步时限从 120 秒调到 600 秒后，空字典比较仍在 boundaries.xl 第 63 行失败，离线 Linux x64 的语言脚本和综合验证第 83 步也复现了同一问题。便携包此前缺少 TOML 写出器更新。先在副本重放旧补丁并核对整包，再同步到当前便携包，复核两套锁文件。

TOML 的 Linux 验证入口改用现行目录。可选检查现在区分普通表中的 type、value 键与测试格式的类型标记，并拒绝没有实际用例的清单。两端均通过本地 2 个合法输入和 1 个非法输入。Windows 另用[回归脚本](../../dev/extlibs/qualification/check_toml_conformance.py)核对 13 组写回结果，包括浮点边界、空键、内嵌零字节和日期精度。未运行完整上游语料。[验证记录](../../dev/release-materials/provenance/extlib-maintenance-netrc-toml-cleanup-20261229.json)

### CSV 文件回滚和接口验证

Windows 写出器在打开临时文件时就保存回滚要用的路径。原版在关闭失败、打开后放弃、写入后放弃三种情形下遇到内存不足都会留下文件。普通目录和中文目录的 6 次对照均能复现。修复后没有残留，原目标、首错与内存计数保持不变。两种目录各通过 49 个分配失败点。验证结束清除本次工作目录，保留外部报告。

[互操作检查](../../tools/check_extlib_csv_interop.py)分批执行 454 项对照，非法输入必须报告格式错误。[接口检查](../../tools/check_extlib_csv_abi.py)支持生成的函数类型断言和旧式声明，19 个接口均通过 C 编译检查。Windows 综合验证 110 项中唯一未达预期的是私有构造器负例仍被编译器接受。只检查，不执行该负例。Linux 完整运行待验。[验证记录](../../dev/release-materials/provenance/extlib-maintenance-csv-rollback-20261229.json)

## Brotli、BZ2、LZ4、Gzip 的 Windows 文件回滚（2026-12-29）

写流关闭后改名失败时，按路径删除还可能因内存不足而失败。四库在写入前核对临时文件标识并保留一个句柄，失败时用它清除原临时文件。旧版每库压缩、解压各残留一次。修复后，64 个关闭后用例和 120 个打开状态用例全部通过。测试先判定失败再清理现场，传入已存在的测试目录会被拒绝。

四库的进度用例均通过本机检查、JIT、独立编译及运行。BZ2 和 LZ4 另通过 C 文件事务的 JIT 和独立程序测试。已重放便携包缺少的四处析构声明，再应用 [回滚补丁](../../dev/extlibs/codec-rollback/package.patch)，两份锁文件重组结果与运行包一致。[验证记录](../../dev/release-materials/provenance/extlib-maintenance-codec-rollback-20261229.json) 仅覆盖上述路径，Linux 和完整生命周期仍需另验。

## Linux x64 双语示例（2026-12-29）

在断开外网的 Linux x64 模拟环境中，20 个包各运行 1 个 XLang 和 1 个 C 示例，共 40 次 JIT、40 次独立编译和 40 次独立程序运行，全部通过。sysinfo 的实时指标按字段规则验证，其余示例的 JIT 与独立程序输出逐一相同。1,212 个输入的摘要均未改变。验证目录已清空，临时镜像已删除。

覆盖 argon2、barcode、color、css、gettext、md4c、semver、sysinfo、procps、crontab、floatEnv、fuzzy、geohash、langdetect、pinyin、plist、qr、slugify、totp、units。本次只核对示例，包级测试和平台限制继续单列。[逐包文件与输出摘要](../../dev/release-materials/provenance/extlib-maintenance-linux-bilingual-20261229.json)

## 压缩库验证目录与访问检查（2026-12-29）

Brotli、BZ2、LZ4、Gzip 的 6 个中央用例使用独占临时目录。检查、JIT、编译和运行共 24 步通过。向每份副本写入断言故障后，JIT 和独立程序共 12 次正确报错并清理目录，原工作目录中的同名文件未改变。8 个只编译的负例检查的是私有方法 `updateNative`，均按预期被拒绝。它们不属于 M3 的构造器测试。

四库及原生全局对象的 PowerShell 与 Bash 验证脚本在退出时清除编译目录。显式目录必须是已有父目录中的新路径。PowerShell 把结果写到相邻的 `.json`，Bash 写到 `.report.txt`，均保留已有文件。两版 PowerShell、Git Bash 的中断与错误路径和 [工作目录测试](../../dev/extlibs/qualification/test_codec_workspaces.py) 已验证。Bash 的 5 个脚本入口使用模拟失败，完整 Linux 包级验收另计。[验证记录](../../dev/release-materials/provenance/extlib-maintenance-codec-workspaces-20261229.json)

## LZMA、Miniz、Snappy、Zstandard 的文件回滚和验证清理（2026-12-29）

四库在 Windows 写入前确认临时文件标识，保留句柄直到改名结束。旧版在关闭写流、改名失败且内存分配受限时，每库压缩与解压各残留一次。修复后每库 16 个关闭后用例与 96 个打开状态用例均通过 GCC、XLang JIT 和独立程序验证。安装副本的 4 个文件进度用例也通过检查、JIT、编译和运行。

包内 PowerShell 和 Bash 验证脚本复用独占目录，成功、失败时都在退出前清理。8 个入口在模拟编译器报错后只保留相邻报告。已重放四处便携包析构声明与 [本次补丁](../../dev/extlibs/native-codec-rollback/package.patch)，验证两份锁文件重组结果。[验证记录](../../dev/release-materials/provenance/extlib-maintenance-native-codec-rollback-20261229.json) 不包含完整的 Linux 包测试和顶层对象退出验收。

## progress、roaring、diff 验证目录回收（2026-12-29）

三个包的 Python 验证脚本使用独占临时目录。正常返回、检查失败和异常退出均执行清理，同级 JSON 记录命令、结果、输入指纹和截断后的诊断。分别模拟 GCC 不存在和查询 cc1 失败，修复前六次都留下构建目录，修复后均只新增报告并保留已有文件。

Windows 默认验证覆盖 GCC、JIT 和独立程序。diff 全部通过。progress 与 roaring 的顶层对象独立程序均在输出通过标记后以状态 1 退出，局部对象对照正常。保留 M2 阻断。详见 [分包记录](../../dev/release-materials/provenance/extlib-maintenance-progress-roaring-diff-cleanup-20261229.json)。

## 维护边界

沿用 2026-12-26 分组，排除 25 个 XRT 包、已指定的 15 个包、XGE / XUI / XBot 系列（含 xcdp）和原 E 级 60 个包。xbot.agent 已包含在 E 级内。独立 mqtt、redis 已移除。预览源码、内部依赖和调试变体不单独计数。旧版 xhttp.* 分包单列，保留与 XRT 包名的区别。

[历史矩阵](../普通扩展库发布验收矩阵_2026-10-28.md) · [XRT 名单](../../dev/release-materials/provenance/xrt-all-portable-20261221.json) · [独立包移除记录](../../dev/release-materials/provenance/mqtt-redis-retirement-20261226.json)

## D 组（44）

| 扩展库 | 用途 | 起始证据或待核对项 | 本轮进度 |
| --- | --- | --- | --- |
| `blake2` | BLAKE2 摘要 | 顶层对象退出异常，私有构造器检查也未按预期拒绝。 | M2、M3 源码通过，安装版待修复 |
| `blake3` | BLAKE3 摘要 | 顶层对象退出异常，私有构造器检查也未按预期拒绝。 | M2、M3 源码通过，安装版待修复 |
| `brotli` | Brotli 压缩与解压 | 顶层原生对象的独立程序退出异常，需复测清理顺序。另有文件事务风险记录。 | Windows 关闭后回滚、进度及私有 updateNative 访问检查通过。M2 安装版退出仍待复验。 |
| `bz2` | BZip2 压缩与解压 | 顶层原生对象的独立程序退出异常，需复测清理顺序。另有文件事务风险记录。 | Windows 关闭后回滚、进度及私有 updateNative 访问检查通过。M2 安装版退出仍待复验。 |
| `consistent_hash` | 一致性哈希 | 顶层原生对象的独立程序退出异常，需复测清理顺序。 | M2 源码通过，安装版退出仍异常 |
| `cString` | C 文本互操作 | 登记的 c_size 字符串插值正例失败。 | Windows 27 项通过，c_size 插值及输出复验通过，Linux 待验 |
| `csv` | CSV 解析与写入 | 顶层生命周期样例通过，私有构造器负例仍被接受，另有 Windows 文件回滚风险。 | Windows 回滚与 19 个接口检查通过，安装版仍接受私有构造器负例。Linux 待验。 |
| `cuckoo` | 布谷鸟过滤器 | 顶层原生对象的独立程序退出异常，需复测清理顺序。 | M2 源码通过，安装版退出仍异常 |
| `daemon` | 后台服务与 PID 文件 | 顶层原生对象的独立程序退出异常，需复测清理顺序。 | M2 源码通过，安装版退出仍异常 |
| `dotenv` | 环境变量配置解析 | 顶层原生对象的独立程序退出异常，需复测清理顺序。 | M2 源码通过，安装版退出仍异常 |
| `gzip` | Gzip 编解码 | 顶层原生对象的独立程序退出异常，需复测清理顺序。另有文件事务风险记录。 | Windows 关闭后回滚、进度及私有 updateNative 访问检查通过。M2 安装版退出仍待复验。 |
| `hyperloglog` | 基数估计 | 顶层原生对象的独立程序退出异常，需复测清理顺序。 | M2 源码通过，安装版退出仍异常 |
| `json5` | JSON5 解析 | 普通样例通过，动态整数转浮点用例失败。 | 源码与隔离命令行通过，安装版数值转换仍失败 |
| `lru` | LRU 缓存 | 顶层原生对象的独立程序退出异常，需复测清理顺序。 | M2 源码通过，安装版退出仍异常 |
| `lz4` | LZ4 压缩与解压 | 顶层原生对象的独立程序退出异常，需复测清理顺序。另有文件事务风险记录。 | Windows 关闭后回滚、进度及私有 updateNative 访问检查通过。M2 安装版退出仍待复验。 |
| `lzma` | LZMA 与 XZ 编解码 | 顶层原生对象的独立程序退出异常，需复测清理顺序。另有文件事务风险记录。 | Windows 文件回滚、进度测试及验证目录清理通过。M2 安装版退出仍待复验。 |
| `miniz` | Miniz 压缩与解压 | 顶层原生对象的独立程序退出异常，需复测清理顺序。另有文件事务风险记录。 | Windows 文件回滚、进度测试及验证目录清理通过。M2 安装版退出仍待复验。 |
| `money` | 金额与分摊 | 常规计算通过，分摊结果的跨来源数组比较失败。 | Windows 源码编译器通过分摊比较和包级 54 项。安装版金额常规及边界用例通过，跨来源比较两种模式仍失败。Linux 待核。 |
| `netrc` | 网络凭据配置解析 | 语言构造的字典写出用例失败。 | Windows 安装版和离线 Linux x64 各通过 94 项，编译失败后的清理也通过。 |
| `progress` | 终端进度显示 | 顶层原生对象的独立程序退出异常，需复测清理顺序。 | 验证完成后自动清理。Windows 29/30，仅 M2 顶层对象独立程序退出仍失败。 |
| `rapidocr` | OCR 文字识别 | 已有 xlang 实际推理和 C 后处理记录，缺完整 C 推理桥接。 | Windows x64 已补 C 真实推理，52 项检查通过，4 个教程双路径一致。Linux C 检查通过，语言负例在合并门禁超时，单独复跑通过（600 秒上限）。 |
| `roaring` | Roaring 位图 | 顶层原生对象的独立程序退出异常，需复测清理顺序。 | 验证完成后自动清理。Windows 26/27，仅 M2 顶层对象独立程序退出仍失败。 |
| `rtree` | 空间索引 | 顶层原生对象的独立程序退出异常，需复测清理顺序。 | M2 源码通过，安装版退出仍异常 |
| `sharedmem` | 共享内存 | 顶层对象退出异常，私有构造器限制仍需验证。 | M2、M3 源码通过，安装版待修复 |
| `shellwords` | 命令行拆分与引用 | 普通样例通过，跨来源数组比较用例失败。 | Windows 源码编译器通过原比较和包级 81 项。安装版拼接和常规用例通过，拆分结果跨来源比较两种模式仍失败。Linux 待核。 |
| `singleinstance` | 单实例控制 | 双 XL_Context 并行执行仍有失败记录。 | Windows 安装版 43 项通过，双上下文须保持进程目录不变，Linux 待验 |
| `siphash128` | SipHash-128 | 历史冻结候选，本轮核心用例即时运行通过，独立程序退出码为 1。 | 已修复原生编译，核心用例源码通过，安装版退出仍异常 |
| `skiplist` | 跳表 | 顶层原生对象的独立程序退出异常，需复测清理顺序。 | M2 源码通过，安装版退出仍异常 |
| `snappy` | Snappy 压缩与解压 | 顶层原生对象的独立程序退出异常，需复测清理顺序。另有文件事务风险记录。 | Windows 文件回滚、进度测试及验证目录清理通过。M2 安装版退出仍待复验。 |
| `stb_image` | 图像解码 | 私有构造器负例仍被接受，未执行该负例。 | Windows 源码版 27 项通过，安装版与 Linux 的私有构造器限制未生效 |
| `stb_truetype` | TrueType 字体处理 | 字体与位图的两项私有构造器负例仍被接受。 | M3 源码通过 |
| `tabulate` | 表格输出 | 顶层原生对象的独立程序退出异常，需复测清理顺序。 | M2 源码通过，安装版退出仍异常 |
| `toml` | TOML 编解码 | 语言字典作为根对象时发生类型错误。 | 便携包已同步写出器，两端通过本地语法样本。Windows 源码版曾通过 95 项。安装版延时复测和 Linux 仍遇空字典比较失败。 |
| `trie` | 前缀树 | 顶层原生对象的独立程序退出异常，需复测清理顺序。 | M2 源码通过，安装版退出仍异常 |
| `volc.core` | 火山引擎请求签名 | 本次单包导入通过，完整传输依赖旧 xhttp.client，尚缺端到端验证。 | Windows 两版导入、签名、HTTPS 与错误恢复通过，Linux、真实服务和持续负载待验 |
| `volc.phone` | 手机号服务 | 本次单包导入通过，传输链与服务模拟验收仍缺。 | Windows 两版通过示例、响应解析、模拟请求与轮询，其他操作、Linux 和真实服务待验 |
| `volc.sts` | 临时凭证服务 | 本次单包导入通过，需补齐依赖和模拟服务验证。 | Windows 两版通过定型和声明请求、C 预览对照及模拟服务，Linux 和真实服务待验 |
| `watch` | 文件和目录监视 | 顶层对象退出异常，历史记录另有 Linux 路径解析风险。 | M2 源码通过，安装版退出仍异常 |
| `xml.dom` | XML DOM 树 | 外部引用 Node 类型的正例未通过。 | Node 隔离候选通过，待匹配编译器与联合验收 |
| `xml.etree` | XML 元素树 | 外部引用 Element 类型的正例未通过。 | Element 隔离候选通过，待匹配编译器与联合验收 |
| `xml.sax` | XML 流式解析 | 外部引用 Reader 类型的正例未通过。 | Reader 隔离候选通过，待匹配编译器与联合验收 |
| `xxhash` | xxHash 摘要 | 顶层原生对象的独立程序退出异常，需复测清理顺序。 | M2 源码通过，安装版退出仍异常 |
| `zip` | ZIP 归档 | 顶层对象退出异常，另有错误文本和文件事务边界待验。 | M2、M3 源码通过，安装版待修复 |
| `zstd` | Zstandard 压缩与解压 | 顶层原生对象的独立程序退出异常，需复测清理顺序。另有文件事务风险记录。 | Windows 文件回滚、进度测试及验证目录清理通过。M2 安装版退出仍待复验。 |

## C 组（12）

| 扩展库 | 用途 | 起始证据或待核对项 | 本轮进度 |
| --- | --- | --- | --- |
| `bson` | BSON 编解码 | Windows 锁定目标时原子保存可能留下临时文件。 | Windows 顺序编码和帧检查已更新，源码版 113 项通过，安装版锁定回滚与 Linux 待验 |
| `cbor` | CBOR 编解码 | 包级行为已验证，IDE 命令目录与编译器版本绑定待确认。 | IDE 绑定匹配，Windows 75 项与 Python 互读通过，Linux 边界和分配通过，Linux 完整检测与 Android 实机待验 |
| `hcl` | HCL 配置解析 | 全局目录一致性与历史无诊断退出仍需复核。 | 表达式、标量、诊断、Windows 完整门禁和 IDE 通过，Linux 完整检测及历史静默退出待核 |
| `imagehash` | 图像哈希与相似度 | Linux 对应安装缺 stb_image，另有依赖包构造器问题。 | Windows 240 项与 Linux 独立算法对照通过，依赖的构造器限制及 Linux 完整检测待验 |
| `ini` | INI 配置读写 | 历史 GCC 内部错误和 WSL 挂载盘风险仍缺结论。 | Windows 109 项、Linux 三组语言和两组 C 用例通过，历史工具链、Linux 完整检测和 Android 实机待核 |
| `memcached` | 文本协议与单命令客户端 | 旧用例传入 string，当前入口要求 Buffer。包内基础和边界两例通过，未接外部服务。 | Windows 回环通过，待实服复验 |
| `modbus` | Modbus TCP 部分读写与帧解析 | 旧样例应答长度标为 5，实际有 7 字节。仅在副本改成 7 后两种运行都通过。 | Windows 与离线 Linux 通过帧、内存和回环，Android 已链接，设备与长期负载待验 |
| `msgpack` | MessagePack 编解码 | 双平台包级记录完整，IDE 目录绑定待确认。 | IDE 绑定匹配，Windows 78 项与 Python 互读通过，Linux 边界和分配通过，Linux 完整检测与 Android 实机待验 |
| `pkcs` | PKCS 与 DER 处理 | 非法 OID 拒绝后的错误诊断仍有异常，需复测 XRT。 | 源码与 Windows 隔离重建版通过，现有双平台编译器仍各有 48 项 C 诊断失败，待更新复验。 |
| `sqlite` | SQLite 数据库 | 双平台有完整通过记录，历史产物截断、异常退出仍待核清。 | Windows 两版各 86 项、Linux 11 个即时及 5 个独立用例通过，写出修复待交付，历史原因与 Linux 完整检测待核 |
| `stb_image_resize2` | 图像缩放 | 自身验收通过，依赖 stb_image 的构造器边界和旧挂载风险需复核。 | Windows 43 项、Linux 40 种行布局及四库联测通过，Linux 完整检测待验 |
| `tar` | TAR 打包与解包 | 覆盖提取和低内存回滚风险未关闭。 | Windows 默认测试通过，已修复关闭后低内存回滚。覆盖解压与 Linux 待验 |

## B 组（10）

| 扩展库 | 用途 | 起始证据或待核对项 | 本轮进度 |
| --- | --- | --- | --- |
| `aho_corasick` | 多模式字符串匹配 | 曾列入冻结候选。本次核心样例在两种运行方式下通过。 | Windows 46 项及 Linux 基础和边界通过，安装版顶层对象退出与 Linux 完整检测待验 |
| `bloom` | 布隆过滤器 | 曾列入冻结候选。本次核心样例在两种运行方式下通过。 | Windows 联合 64 项和 Linux 基础 JIT 通过，安装版顶层对象退出与 Linux 完整检测待验 |
| `chardet` | 字符编码探测 | 限已支持的 Unicode 编码等范围。 | Windows 34 项通过，含借用字符串与 DLL 复用，Linux 待验 |
| `crc32` | CRC32 校验 | 曾列入冻结候选。本次核心样例在两种运行方式下通过。 | Windows 原生与中央用例通过，公开示例源码通过，安装版退出仍异常 |
| `dns` | 系统地址解析、DNS 名称编码 | 本机解析与名称工具可用，完整 DNS 报文客户端、缓存和 IDNA 不在范围内。 | 修复连续根点和最长名称，56,150 项对照无差异。Windows 双工具通过，Linux 独立编译放宽时限复跑通过，Android ARM64 仅编译链接。 |
| `md5` | MD5 兼容校验 | 曾列入冻结候选。本次核心样例在两种运行方式下通过。 | Windows 原生与中央用例通过，公开示例源码通过，安装版退出仍异常 |
| `mobile` | 移动宿主与资源访问 | Windows、Linux 有运行记录，Android 有构建和打包记录，真机生命周期待验。 | 完整校验资源名。Windows、Linux 交叉编译程序、桌面 JVM、三目标离线恢复和两个 APK 通过。旧 Linux SDK 即时执行和真机待验。 |
| `murmur3` | MurmurHash3 | 曾列入冻结候选。本次核心样例在两种运行方式下通过。 | Windows 37 项通过，含 23 项接口原型，Linux 待验 |
| `sha3` | SHA-3 与 SHAKE | 曾列入冻结候选。本次核心样例在两种运行方式下通过。 | Windows 原生与公开示例通过，M3 源码通过，安装版未拒绝私有调用 |
| `xregex` | 正则表达式匹配与替换 | 遵守匹配器并发使用限制。 | Windows 37 项通过，含分配失败及 50 项原型，Linux 待验 |

## A 组（46）

| 扩展库 | 用途 | 起始证据或待核对项 | 本轮进度 |
| --- | --- | --- | --- |
| `ansi` | 终端 ANSI 转义序列 | 按公开范围有包级通过记录，升级后需复验。 | 修复假名组合浊点和半浊点列宽。Windows、Linux x64 模拟环境及 19 个教程通过，未验证全部终端的渲染效果。 |
| `argon2` | 口令派生与 PHC 字符串 | 按公开范围有包级通过记录，升级后需复验。 | Windows 联合 64 项与 6 个常规输入通过，Linux x64 双语示例通过，完整包待验 |
| `barcode` | 条形码生成 | 按公开范围有包级通过记录，升级后需复验。 | SVG 只分配一次，1,452 份输出保持一致。Windows 36 项和 24 组独立解码通过，Linux 通过 8 次直接运行、9 份独立程序及 3 个教程。 |
| `cli` | 命令行参数解析 | 按公开范围有包级通过记录，升级后需复验。 | 修复方向标记与帮助声明校验。Windows 67 项、Linux 66 步通过，均含 11 份独立程序。两端另通过 12 个教程。 |
| `clipboard` | Windows 剪贴板 | Windows 隔离窗口站验证，Linux 和 Android 实现缺失。 | 修复文本转换错误分类，识别 5 个显示格式，隔离并行测试。Windows 54 项、11 份独立程序、22 个标准格式名及教程通过。 |
| `color` | 颜色表示与转换 | 按公开范围有包级通过记录，升级后需复验。 | 修复 HSV/HSL 半整数舍入。Windows 55 项及 Linux 包级测试通过，两端各核对 13 个教程、72,050 组精确对照。Clang 的 Windows、Linux 程序通过，Android 仅编译。 |
| `com` | Windows COM 调用与派发 | 限 Windows x64。 | Windows 包级检查通过，源码版即时运行和独立链接通过 |
| `crontab` | Cron 调度表达式 | 按公开范围有包级通过记录，升级后需复验。 | Windows 通过，已验长期调度与输入边界，Linux x64 双语示例通过，完整包待验 |
| `css` | CSS 文本处理与注释移除 | 按公开范围有包级通过记录，升级后需复验。 | Windows 通过，已验并发扫描、注释边界和 6 项接口原型，Linux x64 双语示例通过，完整包待验 |
| `diff` | 文本差异比较 | 按公开范围有包级通过记录，升级后需复验。 | Windows 57 步、1,691 组差异对照复验通过，脚本自动清理。此前 19 个故障点、重试、中文行比较、Linux 分段 57 步和两平台各两个教程通过。 |
| `dinov3` | DINOv3 图像特征 | 真实模型有历史证据，模型权重、Linux 图像后端另验。 | 修复输入尺寸和归一化参数校验，核对异常和结果所有权。Windows 教学模型、3 个教程、双线程和 Linux 错误路径通过，正式权重待复验。 |
| `epub` | EPUB 电子书生成 | 按公开范围有包级通过记录，升级后需复验。 | 修复混合行尾与构建失败诊断。Windows 31 项及 Linux 包级测试通过，两端各核对 7 份独立程序、2 个教程和 81 种换行组合。 |
| `fix` | FIX 金融报文 | 按公开范围有包级通过记录，升级后需复验。 | 单缓冲区构帧。Windows 80 项、Linux x64 84 个阶段通过。两端均验证 12 个教程。 |
| `floatEnv` | 线程浮点环境 | 按公开范围有包级通过记录，升级后需复验。 | Windows 通过，已验舍入环境恢复与内部接口访问限制，Linux x64 双语示例通过，完整包待验 |
| `fuzzy` | 模糊字符串匹配 | 按公开范围有包级通过记录，升级后需复验。 | Windows 通过，已验未终止输入、并发及返回值所有权，Linux x64 双语示例通过，完整包待验 |
| `geohash` | 地理位置编码 | 按公开范围有包级通过记录，升级后需复验。 | Windows 双工具与 Linux x64 模拟环境通过。新增 1,056 格公开接口回归，逐精度核对跨经线操作，Android ARM64 仅编译链接。 |
| `gettext` | 翻译目录与上下文查询 | 按公开范围有包级通过记录，升级后需复验。 | Windows 70 项通过，已验 PO 解析和空参数传递，Linux x64 双语示例通过，完整包待验 |
| `graph` | 图结构与图算法 | 按公开范围有包级通过记录，升级后需复验。 | 最少边路径首次发现终点即停止。Windows 80 项，Linux x64 71 个阶段，8 个教程和 30,848 条记录两端一致。 |
| `ical` | 日历数据 | 按公开范围有包级通过记录，升级后需复验。 | 拒绝末尾单独的 CR。Windows 81 项、Linux x64 78 个阶段通过。两端验证 16 个教程。 |
| `json.patch` | JSON Patch 与合并补丁 | 按公开范围有包级通过记录，升级后需复验。 | 根值覆盖跳过多余复制，后续失败不改输入。Windows、Linux 各 96 项、14 个教程通过，跨平台包同步。Android 仅构建。 |
| `langdetect` | 语言识别 | 按公开范围有包级通过记录，升级后需复验。 | Windows 通过，已验打分参考实现与语料对照，Linux x64 双语示例通过，完整包待验 |
| `linalg` | 线性代数与数值计算 | 按公开范围有包级通过记录，升级后需复验。 | 修复二阶矩阵求逆的中间下溢和示例路径。Windows 双工具、Linux x64 模拟环境和 17 个教程通过，额外 10,014 个矩阵对照通过。 |
| `md4c` | Markdown 解析与渲染 | 按公开范围有包级通过记录，升级后需复验。 | Windows 48 项通过，已验 12 个原型及渲染边界，Linux x64 双语示例通过，完整包待验 |
| `onnxruntime` | ONNX 模型推理 | Windows 插件公开调用层有真实模型证据，具体模型和运行库需匹配。 | 修复显式图像桥接失败时的错误回退、批次错误残留和平台路径。Windows 双工具真实 CPU 模型推理、图像张量、3 个教程和独立程序通过。 |
| `op` | Windows 自动化插件 | 仅覆盖插件公开调用层，设备和驱动兼容性需另验。 | 修复极大延时未拒绝的问题。Windows C 和 XLang 边界、4 个基础教程通过。其他接口与设备待核。 |
| `opencv` | OpenCV 图像处理 | Windows 插件的读图、缩放和 ABI 路径有实测。 | 修复仓库根目录的 DLL 和夹具定位，Windows 两版工具、两课和文件输入范例通过。活动桌面截图待验，Linux 仅验证编译与加载失败路径。 |
| `pinyin` | 汉字拼音转换 | 按公开范围有包级通过记录，升级后需复验。 | Windows 42 项通过，已验 完整返回值及直接接管，Linux x64 双语示例通过，完整包待验 |
| `plist` | 属性列表解析和生成 | 按公开范围有包级通过记录，升级后需复验。 | XML 键和标量拒绝子元素。Windows 安装版 585 项、重建版 587 项、2 个教程及便携包通过。Linux x64 双语示例通过，完整包待核。 |
| `procps` | 进程信息与资源占用 | 按公开范围有包级通过记录，升级后需复验。 | 退出进程的 RSS 返回不可用，拒绝多行 statm。Windows 37 项、Linux x64 包级检查通过。两端验证 2 个教程。 |
| `qr` | 二维码编码 | 按公开范围有包级通过记录，升级后需复验。 | Windows 通过，已验编码边界与 C / xlang 输出对照，Linux x64 双语示例通过，完整包待验 |
| `rss` | RSS 与 Atom 数据 | 按公开范围有包级通过记录，升级后需复验。 | Windows 85 项通过，含 Atom 关系、对象投影和示例，Linux 待验 |
| `semver` | 语义版本解析与比较 | 按公开范围有包级通过记录，升级后需复验。 | 修复开放区间交集被提前拒绝，11,147 项对照通过。Windows 双工具、Linux x64 模拟环境和 7 个教程复验通过。Android ARM64 仅编译链接。 |
| `serial` | 串口通信 | 含回环验证，目标设备及驱动另验。 | Windows 两版各 37 项。Linux x64 内存和伪终端验证通过，两端均验证 12 个回环教程。硬件和驱动待验。 |
| `sitemap` | 站点地图 | 按公开范围有包级通过记录，升级后需复验。 | 按字符检查地址上限，保留空字段。Windows、Linux x64 各 74 项通过。两端验证 12 个教程。 |
| `slugify` | URL 短名生成 | 按公开范围有包级通过记录，升级后需复验。 | Windows 通过，已验并发、返回字符串接管和接口原型，Linux x64 双语示例通过，完整包待验 |
| `srt` | 字幕解析与生成 | 按公开范围有包级通过记录，升级后需复验。 | Windows 63 项通过，已验 字幕构造与原始数组输入，Linux 待验 |
| `statistics` | 统计计算 | 按公开范围有包级通过记录，升级后需复验。 | 修复直方图错分，补测分配故障与恢复。Windows 96 项、18 个教程与 24,709 组精确对照通过。Linux 分段通过 96 步，含 20 份独立程序。 |
| `stb_image_write` | 图像编码与写入 | 按公开范围有包级通过记录，升级后需复验。 | Windows 59 项、Linux 双语写图与 108 个 BMP 文件头通过，Linux 完整检测待验 |
| `sysinfo` | 系统信息查询 | 按公开范围有包级通过记录，升级后需复验。 | 修复内存统计行内零字节的误读。Windows 49 项、Linux x64 包级检查通过。两端验证 1 个教程。 |
| `terraform_state` | Terraform 状态读取 | 按公开范围有包级通过记录，升级后需复验。 | 负序列号处理一致。Windows 28 项、Linux x64 包级检查通过。两端均验证 4 个教程。 |
| `totp` | 动态口令 | 按公开范围有包级通过记录，升级后需复验。 | Windows 两版各 26 项、6 个独立程序，Linux x64 包级检查通过。两端验证 3 个教程及失败清理。 |
| `ui.auto` | Windows UI 自动化 | 受控桌面窗口验证，第三方应用兼容性另验。 | 修复跨进程查找与范例路径。受控窗口 C、JIT、独立程序、5 次截图检查和 3 个教程通过。第三方应用另验。 |
| `uia` | Windows UI Automation | Windows 受控窗口验证，长时间压力另验。 | 修复事件退订后关闭、限时只读查找与定位器重查。严格 C、8 份 XLang 独立程序及 3 个教程通过。长时压力另验。 |
| `units` | 单位换算 | 按公开范围有包级通过记录，升级后需复验。 | Windows 通过，已验换算边界、分配失败与并发，Linux x64 双语示例通过，完整包待验 |
| `vcard` | 电子名片 | 按公开范围有包级通过记录，升级后需复验。 | 拒绝文件末尾单独的 CR。Windows 和 Linux 各通过 74 项、4 个教程，Linux 另含内存检查。 |
| `xfeat` | 图像特征提取与定位 | 有真实权重历史记录，最近一轮未完整复验真实权重。 | 修复线程数溢出和查询集清理。Windows 教学模型定位、复用、3 个教程、双线程及 Linux 结果测试通过，正式权重待复验。 |

## L 组（10）

| 扩展库 | 用途 | 起始证据或待核对项 | 本轮进度 |
| --- | --- | --- | --- |
| `xhttp.body_file` | 异步文件正文 | 导入失败，第 150 行找不到 AsyncFile.detach。未计为已完成迁移。 | C 入口匹配 c_ulonglong。Windows 与 Linux x64 均通过 3 个文件用例和 3 个所有权用例，持续负载待验。 |
| `xhttp.client` | 旧 HTTP 客户端 | 导入失败，第 309 行找不到 QueryParams.nativeHandle。新版 xhttp-client 接口需要迁移。 | Windows 四项通过。两套公开头文件通过编译检查，Linux 客户端运行和持续负载待验。 |
| `xhttp.multipart` | 分段报文构建和解析 | 可导入，但 boundaries.xl 第 76 行找不到 Buffer.appendRaw。隔离升级已并入 xhttp。 | 已修复长度参数，Windows 两版及 Linux x64 各 2 项通过。 |
| `xhttp.body` | 正文源与读取器 | 可导入。隔离升级已移除这一独立包，新接口使用 xhttp。 | Windows 两版及 Linux x64 通过正文、二进制拼接和回调释放，Windows 核对 26 个 C 声明。持续负载待验。 |
| `xhttp.body_async` | 异步正文读取 | 可导入。隔离升级已并入 xhttp。 | Windows 两版及 Linux x64 通过异步读取和独立程序退出检查，持续负载待验。 |
| `xhttp.body_codec` | 正文压缩编解码 | 可导入。隔离升级已并入 xhttp。 | Windows 两版及 Linux x64 通过编解码和独立程序退出检查，持续负载待验。 |
| `xhttp.body_decode` | 正文解码 | 可导入。隔离升级已并入 xhttp。 | Windows 两版及 Linux x64 包内用例通过。 |
| `xhttp.body_stream` | 流式正文 | 可导入。隔离升级已并入 xhttp。 | Windows 两版及 Linux x64 通过流、读取器与数据块退出检查，持续负载待验。 |
| `xhttp.form_data` | 表单数据构建和解析 | 可导入。隔离升级已并入 xhttp。 | Windows 两版及 Linux x64 通过 2 个包内用例。 |
| `xhttp.protocol` | HTTP 标头与协议工具 | 可导入。隔离升级已并入 xhttp。 | Windows 两版及 Linux x64 通过 6 项和析构计数，Windows 核对 50 个 C 声明。持续负载待验。 |
