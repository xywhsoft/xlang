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

## 维护边界

沿用 2026-12-26 分组，排除 25 个 XRT 包、已指定的 15 个包、XGE / XUI / XBot 系列（含 xcdp）和原 E 级 60 个包。xbot.agent 已包含在 E 级内。独立 mqtt、redis 已移除。预览源码、内部依赖和调试变体不单独计数。旧版 xhttp.* 分包单列，保留与 XRT 包名的区别。

[历史矩阵](../普通扩展库发布验收矩阵_2026-10-28.md) · [XRT 名单](../../dev/release-materials/provenance/xrt-all-portable-20261221.json) · [独立包移除记录](../../dev/release-materials/provenance/mqtt-redis-retirement-20261226.json)

## D 组（44）

| 扩展库 | 用途 | 起始证据或待核对项 | 本轮进度 |
| --- | --- | --- | --- |
| `blake2` | BLAKE2 摘要 | 顶层对象退出异常，私有构造器检查也未按预期拒绝。 | M2、M3 源码通过 |
| `blake3` | BLAKE3 摘要 | 顶层对象退出异常，私有构造器检查也未按预期拒绝。 | M2、M3 源码通过 |
| `brotli` | Brotli 压缩与解压 | 顶层原生对象的独立程序退出异常，需复测清理顺序。另有文件事务风险记录。 | M2 |
| `bz2` | BZip2 压缩与解压 | 顶层原生对象的独立程序退出异常，需复测清理顺序。另有文件事务风险记录。 | M2 |
| `consistent_hash` | 一致性哈希 | 顶层原生对象的独立程序退出异常，需复测清理顺序。 | M2 |
| `cString` | C 文本互操作 | 登记的 c_size 字符串插值正例失败。 | Windows 27 项通过，c_size 插值及输出复验通过，Linux 待验 |
| `csv` | CSV 解析与写入 | 顶层生命周期样例通过，私有构造器负例仍被接受，另有 Windows 文件回滚风险。 | M3 源码通过 |
| `cuckoo` | 布谷鸟过滤器 | 顶层原生对象的独立程序退出异常，需复测清理顺序。 | M2 |
| `daemon` | 后台服务与 PID 文件 | 顶层原生对象的独立程序退出异常，需复测清理顺序。 | M2 |
| `dotenv` | 环境变量配置解析 | 顶层原生对象的独立程序退出异常，需复测清理顺序。 | M2 |
| `gzip` | Gzip 编解码 | 顶层原生对象的独立程序退出异常，需复测清理顺序。另有文件事务风险记录。 | M2 |
| `hyperloglog` | 基数估计 | 顶层原生对象的独立程序退出异常，需复测清理顺序。 | M2 |
| `json5` | JSON5 解析 | 普通样例通过，动态整数转浮点用例失败。 | 待复验 |
| `lru` | LRU 缓存 | 顶层原生对象的独立程序退出异常，需复测清理顺序。 | M2 |
| `lz4` | LZ4 压缩与解压 | 顶层原生对象的独立程序退出异常，需复测清理顺序。另有文件事务风险记录。 | M2 |
| `lzma` | LZMA 与 XZ 编解码 | 顶层原生对象的独立程序退出异常，需复测清理顺序。另有文件事务风险记录。 | M2 |
| `miniz` | Miniz 压缩与解压 | 顶层原生对象的独立程序退出异常，需复测清理顺序。另有文件事务风险记录。 | M2 |
| `money` | 金额与分摊 | 常规计算通过，分摊结果的跨来源数组比较失败。 | 待复验 |
| `netrc` | 网络凭据配置解析 | 语言构造的字典写出用例失败。 | 待复验 |
| `progress` | 终端进度显示 | 顶层原生对象的独立程序退出异常，需复测清理顺序。 | M2 |
| `rapidocr` | OCR 文字识别 | 已有 xlang 实际推理和 C 后处理记录，缺完整 C 推理桥接。 | 待复验 |
| `roaring` | Roaring 位图 | 顶层原生对象的独立程序退出异常，需复测清理顺序。 | M2 |
| `rtree` | 空间索引 | 顶层原生对象的独立程序退出异常，需复测清理顺序。 | M2 |
| `sharedmem` | 共享内存 | 顶层对象退出异常，私有构造器限制仍需验证。 | M2、M3 源码通过 |
| `shellwords` | 命令行拆分与引用 | 普通样例通过，跨来源数组比较用例失败。 | 待复验 |
| `singleinstance` | 单实例控制 | 双 XL_Context 并行执行仍有失败记录。 | 待复验 |
| `siphash128` | SipHash-128 | 历史冻结候选，本轮核心用例即时运行通过，独立程序退出码为 1。 | 已修复原生编译，核心用例 AOT 退出仍异常 |
| `skiplist` | 跳表 | 顶层原生对象的独立程序退出异常，需复测清理顺序。 | M2 |
| `snappy` | Snappy 压缩与解压 | 顶层原生对象的独立程序退出异常，需复测清理顺序。另有文件事务风险记录。 | M2 |
| `stb_image` | 图像解码 | 私有构造器负例仍被接受，未执行该负例。 | M3 源码通过 |
| `stb_truetype` | TrueType 字体处理 | 字体与位图的两项私有构造器负例仍被接受。 | M3 源码通过 |
| `tabulate` | 表格输出 | 顶层原生对象的独立程序退出异常，需复测清理顺序。 | M2 |
| `toml` | TOML 编解码 | 语言字典作为根对象时发生类型错误。 | 待复验 |
| `trie` | 前缀树 | 顶层原生对象的独立程序退出异常，需复测清理顺序。 | M2 |
| `volc.core` | 火山引擎请求签名 | 本次单包导入通过，完整传输依赖旧 xhttp.client，尚缺端到端验证。 | 待复验 |
| `volc.phone` | 手机号服务 | 本次单包导入通过，传输链与服务模拟验收仍缺。 | 待复验 |
| `volc.sts` | 临时凭证服务 | 本次单包导入通过，需补齐依赖和模拟服务验证。 | 待复验 |
| `watch` | 文件和目录监视 | 顶层对象退出异常，历史记录另有 Linux 路径解析风险。 | M2 |
| `xml.dom` | XML DOM 树 | 外部引用 Node 类型的正例未通过。 | 待复验 |
| `xml.etree` | XML 元素树 | 外部引用 Element 类型的正例未通过。 | 待复验 |
| `xml.sax` | XML 流式解析 | 外部引用 Reader 类型的正例未通过。 | 待复验 |
| `xxhash` | xxHash 摘要 | 顶层原生对象的独立程序退出异常，需复测清理顺序。 | M2 |
| `zip` | ZIP 归档 | 顶层对象退出异常，另有错误文本和文件事务边界待验。 | M2、M3 源码通过 |
| `zstd` | Zstandard 压缩与解压 | 顶层原生对象的独立程序退出异常，需复测清理顺序。另有文件事务风险记录。 | M2 |

## C 组（12）

| 扩展库 | 用途 | 起始证据或待核对项 | 本轮进度 |
| --- | --- | --- | --- |
| `bson` | BSON 编解码 | Windows 锁定目标时原子保存可能留下临时文件。 | 待复验 |
| `cbor` | CBOR 编解码 | 包级行为已验证，IDE 命令目录与编译器版本绑定待确认。 | 待复验 |
| `hcl` | HCL 配置解析 | 全局目录一致性与历史无诊断退出仍需复核。 | 待复验 |
| `imagehash` | 图像哈希与相似度 | Linux 对应安装缺 stb_image，另有依赖包构造器问题。 | 待复验 |
| `ini` | INI 配置读写 | 历史 GCC 内部错误和 WSL 挂载盘风险仍缺结论。 | 待复验 |
| `memcached` | 文本协议与单命令客户端 | 旧用例传入 string，当前入口要求 Buffer。包内基础和边界两例通过，未接外部服务。 | Windows 回环通过，待实服复验 |
| `modbus` | Modbus TCP 部分读写与帧解析 | 旧样例应答长度标为 5，实际有 7 字节。仅在副本改成 7 后两种运行都通过。 | 待复验 |
| `msgpack` | MessagePack 编解码 | 双平台包级记录完整，IDE 目录绑定待确认。 | 待复验 |
| `pkcs` | PKCS 与 DER 处理 | 非法 OID 拒绝后的错误诊断仍有异常，需复测 XRT。 | 待复验 |
| `sqlite` | SQLite 数据库 | 双平台有完整通过记录，历史产物截断、异常退出仍待核清。 | 待复验 |
| `stb_image_resize2` | 图像缩放 | 自身验收通过，依赖 stb_image 的构造器边界和旧挂载风险需复核。 | 待复验 |
| `tar` | TAR 打包与解包 | 覆盖提取和低内存回滚风险未关闭。 | Windows 默认测试通过，已修复关闭后低内存回滚。覆盖解压与 Linux 待验 |

## B 组（10）

| 扩展库 | 用途 | 起始证据或待核对项 | 本轮进度 |
| --- | --- | --- | --- |
| `aho_corasick` | 多模式字符串匹配 | 曾列入冻结候选。本次核心样例在两种运行方式下通过。 | 待复验 |
| `bloom` | 布隆过滤器 | 曾列入冻结候选。本次核心样例在两种运行方式下通过。 | 待复验 |
| `chardet` | 字符编码探测 | 限已支持的 Unicode 编码等范围。 | Windows 34 项通过，含借用字符串与 DLL 复用，Linux 待验 |
| `crc32` | CRC32 校验 | 曾列入冻结候选。本次核心样例在两种运行方式下通过。 | Windows 原生与中央用例通过，公开示例 AOT 退出异常 |
| `dns` | 系统地址解析、DNS 名称编码 | 本机解析与名称工具可用，完整 DNS 报文客户端、缓存和 IDNA 不在范围内。 | 待复验 |
| `md5` | MD5 兼容校验 | 曾列入冻结候选。本次核心样例在两种运行方式下通过。 | Windows 原生与中央用例通过，公开示例 AOT 退出异常 |
| `mobile` | 移动宿主与资源访问 | Windows、Linux 有运行记录，Android 有构建和打包记录，真机生命周期待验。 | 待复验 |
| `murmur3` | MurmurHash3 | 曾列入冻结候选。本次核心样例在两种运行方式下通过。 | Windows 37 项通过，含 23 项接口原型，Linux 待验 |
| `sha3` | SHA-3 与 SHAKE | 曾列入冻结候选。本次核心样例在两种运行方式下通过。 | Windows 原生通过，M3 源码通过，安装版未拒绝私有调用 |
| `xregex` | 正则表达式匹配与替换 | 遵守匹配器并发使用限制。 | Windows 37 项通过，含分配失败及 50 项原型，Linux 待验 |

## A 组（46）

| 扩展库 | 用途 | 起始证据或待核对项 | 本轮进度 |
| --- | --- | --- | --- |
| `ansi` | 终端 ANSI 转义序列 | 按公开范围有包级通过记录，升级后需复验。 | 待复验 |
| `argon2` | 口令派生与 PHC 字符串 | 按公开范围有包级通过记录，升级后需复验。 | 待复验 |
| `barcode` | 条形码生成 | 按公开范围有包级通过记录，升级后需复验。 | 待复验 |
| `cli` | 命令行参数解析 | 按公开范围有包级通过记录，升级后需复验。 | 待复验 |
| `clipboard` | Windows 剪贴板 | Windows 隔离窗口站验证，Linux 和 Android 实现缺失。 | 待复验 |
| `color` | 颜色表示与转换 | 按公开范围有包级通过记录，升级后需复验。 | 待复验 |
| `com` | Windows COM 调用与派发 | 限 Windows x64。 | Windows 包级检查通过，源码版即时运行和独立链接通过 |
| `crontab` | Cron 调度表达式 | 按公开范围有包级通过记录，升级后需复验。 | Windows 通过，已验长期调度与输入边界，Linux 待验 |
| `css` | CSS 文本处理与注释移除 | 按公开范围有包级通过记录，升级后需复验。 | Windows 通过，已验并发扫描、注释边界和 6 项接口原型，Linux 待验 |
| `diff` | 文本差异比较 | 按公开范围有包级通过记录，升级后需复验。 | 待复验 |
| `dinov3` | DINOv3 图像特征 | 真实模型有历史证据，模型权重、Linux 图像后端另验。 | 待复验 |
| `epub` | EPUB 电子书生成 | 按公开范围有包级通过记录，升级后需复验。 | 待复验 |
| `fix` | FIX 金融报文 | 按公开范围有包级通过记录，升级后需复验。 | 待复验 |
| `floatEnv` | 线程浮点环境 | 按公开范围有包级通过记录，升级后需复验。 | Windows 通过，已验舍入环境恢复与内部接口访问限制，Linux 待验 |
| `fuzzy` | 模糊字符串匹配 | 按公开范围有包级通过记录，升级后需复验。 | Windows 通过，已验未终止输入、并发及返回值所有权，Linux 待验 |
| `geohash` | 地理位置编码 | 按公开范围有包级通过记录，升级后需复验。 | 待复验 |
| `gettext` | 翻译目录与上下文查询 | 按公开范围有包级通过记录，升级后需复验。 | Windows 70 项通过，已验 PO 解析和空参数传递，Linux 待验 |
| `graph` | 图结构与图算法 | 按公开范围有包级通过记录，升级后需复验。 | 待复验 |
| `ical` | 日历数据 | 按公开范围有包级通过记录，升级后需复验。 | 待复验 |
| `json.patch` | JSON Patch 与合并补丁 | 按公开范围有包级通过记录，升级后需复验。 | 待复验 |
| `langdetect` | 语言识别 | 按公开范围有包级通过记录，升级后需复验。 | Windows 通过，已验打分参考实现与语料对照，Linux 待验 |
| `linalg` | 线性代数与数值计算 | 按公开范围有包级通过记录，升级后需复验。 | 待复验 |
| `md4c` | Markdown 解析与渲染 | 按公开范围有包级通过记录，升级后需复验。 | Windows 48 项通过，已验 12 个原型及渲染边界，Linux 待验 |
| `onnxruntime` | ONNX 模型推理 | Windows 插件公开调用层有真实模型证据，具体模型和运行库需匹配。 | 待复验 |
| `op` | Windows 自动化插件 | 仅覆盖插件公开调用层，设备和驱动兼容性需另验。 | 待复验 |
| `opencv` | OpenCV 图像处理 | Windows 插件的读图、缩放和 ABI 路径有实测。 | 待复验 |
| `pinyin` | 汉字拼音转换 | 按公开范围有包级通过记录，升级后需复验。 | Windows 42 项通过，已验 完整返回值及直接接管，Linux 待验 |
| `plist` | 属性列表解析和生成 | 按公开范围有包级通过记录，升级后需复验。 | 待复验 |
| `procps` | 进程信息与资源占用 | 按公开范围有包级通过记录，升级后需复验。 | 待复验 |
| `qr` | 二维码编码 | 按公开范围有包级通过记录，升级后需复验。 | Windows 通过，已验编码边界与 C / xlang 输出对照，Linux 待验 |
| `rss` | RSS 与 Atom 数据 | 按公开范围有包级通过记录，升级后需复验。 | Windows 85 项通过，含 Atom 关系、对象投影和示例，Linux 待验 |
| `semver` | 语义版本解析与比较 | 按公开范围有包级通过记录，升级后需复验。 | 待复验 |
| `serial` | 串口通信 | 含回环验证，目标设备及驱动另验。 | 待复验 |
| `sitemap` | 站点地图 | 按公开范围有包级通过记录，升级后需复验。 | 待复验 |
| `slugify` | URL 短名生成 | 按公开范围有包级通过记录，升级后需复验。 | Windows 通过，已验并发、返回字符串接管和接口原型，Linux 待验 |
| `srt` | 字幕解析与生成 | 按公开范围有包级通过记录，升级后需复验。 | Windows 63 项通过，已验 字幕构造与原始数组输入，Linux 待验 |
| `statistics` | 统计计算 | 按公开范围有包级通过记录，升级后需复验。 | 待复验 |
| `stb_image_write` | 图像编码与写入 | 按公开范围有包级通过记录，升级后需复验。 | 待复验 |
| `sysinfo` | 系统信息查询 | 按公开范围有包级通过记录，升级后需复验。 | 待复验 |
| `terraform_state` | Terraform 状态读取 | 按公开范围有包级通过记录，升级后需复验。 | 待复验 |
| `totp` | 动态口令 | 按公开范围有包级通过记录，升级后需复验。 | 待复验 |
| `ui.auto` | Windows UI 自动化 | 受控桌面窗口验证，第三方应用兼容性另验。 | 待复验 |
| `uia` | Windows UI Automation | Windows 受控窗口验证，长时间压力另验。 | 待复验 |
| `units` | 单位换算 | 按公开范围有包级通过记录，升级后需复验。 | Windows 通过，已验换算边界、分配失败与并发，Linux 待验 |
| `vcard` | 电子名片 | 按公开范围有包级通过记录，升级后需复验。 | 待复验 |
| `xfeat` | 图像特征提取与定位 | 有真实权重历史记录，最近一轮未完整复验真实权重。 | 待复验 |

## L 组（10）

| 扩展库 | 用途 | 起始证据或待核对项 | 本轮进度 |
| --- | --- | --- | --- |
| `xhttp.body_file` | 异步文件正文 | 导入失败，第 150 行找不到 AsyncFile.detach。未计为已完成迁移。 | 待复验 |
| `xhttp.client` | 旧 HTTP 客户端 | 导入失败，第 309 行找不到 QueryParams.nativeHandle。新版 xhttp-client 接口需要迁移。 | 待复验 |
| `xhttp.multipart` | 分段报文构建和解析 | 可导入，但 boundaries.xl 第 76 行找不到 Buffer.appendRaw。隔离升级已并入 xhttp。 | 待复验 |
| `xhttp.body` | 正文源与读取器 | 可导入。隔离升级已移除这一独立包，新接口使用 xhttp。 | 待复验 |
| `xhttp.body_async` | 异步正文读取 | 可导入。隔离升级已并入 xhttp。 | 待复验 |
| `xhttp.body_codec` | 正文压缩编解码 | 可导入。隔离升级已并入 xhttp。 | 待复验 |
| `xhttp.body_decode` | 正文解码 | 可导入。隔离升级已并入 xhttp。 | 待复验 |
| `xhttp.body_stream` | 流式正文 | 可导入。隔离升级已并入 xhttp。 | 待复验 |
| `xhttp.form_data` | 表单数据构建和解析 | 可导入。隔离升级已并入 xhttp。 | 待复验 |
| `xhttp.protocol` | HTTP 标头与协议工具 | 可导入。隔离升级已并入 xhttp。 | 待复验 |
