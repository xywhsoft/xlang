# xlang 范例与教学重构

[从范例学 xlang](../examples/learn/README.md) 是学习入口。源码维护在仓库的 `examples/learn/`，通过同一份目录部署到两平台的 `release/<平台>/examples/learn/`。此前发布例程、平台包自己的范例和维护用回归依现有入口运行。迁移某个旧入口前，先核对现有文档、脚本、IDE 与目录引用；有等效新范例和运行证据后再替换。

## 学习顺序

| 阶段 | 语言特性 | 标准库 | 扩展库 |
| --- | --- | --- | --- |
| 入门 | 第一行代码，变量与常量，运算，分支，循环，函数 | 输出，文本清理与拆分，路径拼接 | 导入扩展包，读取一项配置 |
| 核心 | 数组、字典、集合和可空类型，模块，错误，类和方法 | JSON、文件与目录、时间、日志、模板 | 数据格式、压缩、嵌入式数据库的单项用法 |
| 进阶 | 闭包、泛型、协议、所有权，异步，C ABI | 二进制数据、进程、并发、网络、本地服务 | 平台能力、原生资源生命周期、事务、失败恢复 |
| 综合 | 从独立文件到多模块项目 | 用前面的接口做一个有输入和输出的小工具 | 组合已学能力，给出运行条件、结果与清理办法 |

专题内的顺序也遵循从小到大。例如，先读一项 YAML 配置，再读序列并处理非法文档，最后在完整程序里加载配置。平台或运行条件确有差异的主题，在条目里写明依赖与验证范围。

## 编写与验收

- 每课引入一个主要概念。先给能运行的完整源码，再给读者可以改动的输入或边界。业务场景服务于当前概念，代码注释解释容易误解的语义。
- 常规范例使用固定输入或隔离的临时文件。需要服务的例子使用本地可控实例并写出启动与清理步骤。图形与设备例子写明无头或交互前置条件。
- 高频扩展能力按操作拆开。每个包说明版本、平台与原生依赖。包内 API 范例可作为专题深化阅读。异常注入、性能和平台守卫使用各自测试入口。
- 在 `examples/learn/catalog.json` 登记源码、标题、精确的标准输出和扩展版本。当前发行目录仅在一个平台包含依赖时，在条目标明平台；报告列出这些课程的未运行原因。在学习入口补上阅读顺序。常规课程用实际编译器执行 `xl check` 和 `xl run`，加 `--aot` 时执行独立程序。C 宿主课程先执行 `xl check`，再生成共享库与头文件，由 GCC（Windows 使用 MinGW）编译并运行独立 C 宿主。
- 退役旧入口前逐个登记替换路径、共享资源及剩余条件。覆盖按可教的能力和已验证的运行环境记账，平台暂缺的条目标明原因。

部署并验收本机发行目录时，从仓库根目录运行：

```sh
python -X utf8 tools/check_learning_examples.py --install --report build/learning-examples/results.json
```

有全部课程依赖时可加 `--aot`，检查独立程序的结果。Linux 的 XGE 独立构建使用当前运行目录里匹配的 `static/xge3/` 包变体。动态包独立运行时，验收器会随桥接库部署同一包内并置的共享库。LevelDB 与 RocksDB 依靠这些文件加载原生数据库。用 `--track language --track stdlib` 可在只有核心编译器的环境执行课程。用 `--lesson extlibs/leveldb/01_put_get.xl` 可按课程目录中的路径单独验收一课。查阅旧资料的入口仍在两端实际发布目录。

交互式输入课程可在目录条目中添加字符串字段 `stdin`，例如 `"stdin": "tea\n3\n"`。验收器仅在运行课程时送入这段 UTF-8 文本，随后关闭输入流。脚本和独立程序各收到完整的一份。空串表示立即遇到输入结束，省略字段时沿用父进程的标准输入。课首同时写明手动输入的内容与顺序。

验收器为每课单独创建临时目录，运行结束或失败后即释放该课的独立程序和依赖副本，再开始下一课。临时目录无法创建时，报告会保留该课的失败原因。需要切换临时盘时，可在启动验收器前为当前进程选择有足够空间的临时目录。Windows 下可设置 `TEMP` 和 `TMP`，Linux 下可设置 `TMPDIR`。

## 从 API 名称查短课

在仓库根目录用当前的 `xl` 和对应发行目录的 `data/commands.json` 建立索引。先选一组课程试跑。可重复指定 `--track`，也可用 `--chapter` 限定范围。需要另选同版本命令目录时传入 `--catalog`。

```powershell
python -X utf8 tools/learning_api_index.py --chapter stdlib/01-text stdlib/05-bytes --report build/learning-examples/text-index.json --markdown build/learning-examples/text-api.md
$index = Get-Content -Raw -Encoding UTF8 build/learning-examples/text-index.json | ConvertFrom-Json
$index.groups.'standard.function'.found.'string.format'
$index.groups.'standard.method'.found.'Utf8Validator.feed'
```

用编辑器打开生成的 `text-api.md`，查找 `string.format`，点击课名即可阅读范例。`--markdown` 是可选项，每个名称最多列三份入口文件。优先选择对应库的课程，再按文件字节数从小到大排序。同一课的多个位置只显示最早一行。编辑器若不支持 `#L` 行号跳转，可按链接中写明的行号查找。

JSON 报告保留全部匹配位置，路径相对于 `examples/learn/`，末尾数字是源码行号。报告分别列出标准库和扩展库的函数、方法与字段，按公开名称合并同名重载。工具只统计编译器语义索引能识别的入口源码调用、属性读取和字段访问。命令目录中以 `类型.字段 as 类型` 声明的成员单列到 `field` 组，读写均计入，带取值函数的属性保留在 `method` 组。可以识别有明确类型和目标符号的构造调用与静态方法，例如 `Buffer(16)` 记作 `Buffer.create`，`Buffer.fromHex("41")` 记作 `Buffer.fromHex`。辅助模块、通过别名或函数值进行的间接调用等可能未计入。常量、类型和语言关键字不在统计范围内。

`unmatched` 表示已分析的课程里未匹配到该名称。先看 `checked`、`otherPlatform` 和 `errors` 确认范围。遇到编译失败或语义索引超出编译器大小上限时，工具保留其他课程的结果，并返回非零状态。选出缺少的用法后，仍须通过课程验收器核对实际运行结果。索引不证明分支执行情况或各重载都已运行。

## 现有范例迁移

首次盘点中，Windows 有 13 个教程脚本、38 个语言速查脚本、69 个标准库脚本与 225 个集中扩展库脚本。Linux 发布树没有同样的基础教程目录，实际安装的扩展包集合也不同。现有测试覆盖入口、C 宿主与部分期望输出，学习目录补入短例、练习以及可执行的预期结果。

首批建立语言入门、文本与 JSON、YAML 配置三个入口。第二批增加基础语法、文件、日期、二进制数据和 vCard。第三批推进到模块、对象和 C 混编，新增命令行、Base64 等课程，并为三个方向建立各自的索引。第四批补入异步、环境、摘要和数字地址，串联 YAML 序列、路径和循环编写库存报告。各平台以实际安装的包为准。第五批提供 Windows 上的 CSV、TOML、SQLite、Zstd，并在两平台加入 XGE 无窗口形状、子进程、HTTP 和 WebSocket 帧头。第六批补上旧教程常把多个概念放在一起的字面量、循环退出、函数调用和对象生命周期，调整语言索引的阅读顺序。第七批增加独立 C 宿主、作用域析构、本机 TCP、HTTP 正文和 WebSocket 握手等课程。原版教程入口转接新课程，原版生成 C 的核验改由匹配 SDK、运行库和现行 ABI 的夹具执行。第八批扩展到两端都已安装的 LevelDB、RocksDB、Redis 与 XUI，并加入本机 UDP 课程。第九批加入串口软件回环和 XGE3D 的 CPU 矩阵练习，扩展库索引按使用场景分组。

旧 Windows 教程按下表核对。部分迁移的文件仍适合查阅章节里尚未补齐的主题。

| 旧课 | 学习目录已覆盖 | 后续展开 |
| --- | --- | --- |
| 01 入口和源码布局 | 第一行程序、UTF-8 文本、显式入口、命令行参数、中文标识符、语句分隔和嵌套注释 | 组合入口、标识符和源码布局 |
| 02 变量和字面量 | 显式类型、推断、常量、动态值、进制、浮点与科学计数法、转义、原始与多行字符串、日期和时刻字面量 | 对照不同类型的默认值 |
| 03 运算符 | 算术、比较、逻辑短路、位移和异或、条件表达式、数组与字符串成员判断、空赋值与安全索引、加减复合赋值和位取反 | 乘、除和取余的复合赋值 |
| 04 控制流 | 分支、分支链、范围循环的步长、索引和值、条件循环、后判断循环、退出两层与继续外层 | 组合过滤和提前退出 |
| 05 函数 | 返回值、多返回值、默认参数、命名实参、位置与命名可变参数、重载 | 函数调用专题可按新课程学习 |
| 06 函数值与闭包 | 函数值、捕获、匿名函数、同签名函数的数组和 `xcall` | 在同一调用中组合函数参数、闭包和函数数组 |
| 07 容器 | 数组、字典、集合、稀疏列表的读写、遍历及与动态值的转换 | 在同一程序里组合不同容器与动态值 |
| 08 泛型 | 泛型函数、泛型类、独立推断两个类型参数、具体和泛型重载 | 用类型别名构造泛型对象 |
| 09 类与生命周期 | 类、构造、方法、继承、作用域析构与继承链的析构顺序 | 在析构中记录基类对象的状态 |
| 10 C 互操作与原生类 | 调用 C 外部函数 | 原生类、借用与拥有 |
| 11 导出到 C | 生成 C 头文件、独立宿主调用函数、接收多返回值及读写导出数据 | 原版回归保留直接编译生成 C 并链接当前运行库的检查 |
| 12 错误与文档 | 抛出和捕捉输入错误、观察 `finally` 的执行顺序、在函数文档块中附上调用示例 | 在同一函数中写文档、验证输入和抛错 |
| 13 现代类型语义 | 可空值收窄、默认值、协议、带值枚举、穷尽匹配、弱引用和安全成员访问 | 用小整数作为枚举的底层类型 |

## 标准库与扩展库的迁移顺序

标准库先围绕读者要完成的操作组织，再在课内注明对应模块。

| 现有专题 | 学习路线 |
| --- | --- |
| core、text | 文本、数字、编码与容器。已拆出清理、长度、拆分、格式化、JSON、JSON Lines 与 Base64。 |
| core、math、random | 从带位宽的数字解析到取整、容差、几何和可复现的随机序列，再组合出距离核对程序。 |
| io | 从路径和定长数据，到文件读写、缓冲、流和关闭。临时文件课演示清理。 |
| time | 从固定日期的格式化与解析，到比较、时长和单调计时。 |
| process | 从参数与环境变量，到启动子进程、收集输出、检查退出码。 |
| concurrent | 先等线程结束，再练共享状态、任务组、工作池、结果和取消。综合课用通道交接批量任务。 |
| net、http、websocket | 从地址和纯文本协议操作，到本机服务、双向通信和资源关闭。 |
| crypto | 从公开输入的摘要，到完整性验证和各类数据的生命周期。 |

扩展库先覆盖两平台共有且能离线实测的包，再扩展到需要具有指定平台能力、本地服务或第三方资产的包。数据格式按读取标量、集合、错误和写回递进。命令行按位置参数、选项、验证和用法提示递进。数据库按连接、单项操作、参数、事务和失败处理递进。集成应用与图形程序保留所需资产和工程入口，路径切换随实际验收推进。

第七批按实际安装的清单盘点课程余量。公开包排除私有后端和内部依赖。包目录里现有的 .xl 示例用于专题参考和迁移调研。

| 本地发行目录 | 公开扩展包 | 自带 .xl 范例的包 | 新课程已覆盖的包 |
| --- | ---: | ---: | ---: |
| Windows x64 | 208 | 81 | 9 |
| Linux x64 | 11 | 11 | 5 |

第九批覆盖 Windows 已安装的 15 个公开包和 Linux 已安装的 11 个公开包。Linux 发行目录随后收录了 RabbitMQ 2.0.0，盘点时共有 12 个公开包。串口软件回环在两端均可运行，实际设备另需指定连接。数据库和消息队列的实时课程用独立本机实例验收。

第十批提供[多文件库存工具](../examples/learn/stdlib/12-inventory/README.md)，把命令行、文件、JSON、模块和错误处理串起来。验收器将配套 JSON 放到每次运行的临时工作目录，读者可以直接换数据文件练习。Windows 增加 INI、JSON Patch 和 ZIP 三个包的入门课，每个包都从一步可见的结果进入第二个用法。

第十批结束时，课程覆盖 Windows 已安装的 18 个公开包（共 208 个）和 Linux 已安装的 11 个公开包（共 12 个）。

第十一批在定长 HTTP 正文之后加入分块解码，再用本机回环 TCP 完成请求和响应。RabbitMQ 课程把队列为空、发布消息和用交付标签确认拆开讲。旧 `examples/extlibs/net/rabbitmq.xl` 和包内的 `examples/message.xl` 可在学完两课后作为二进制消息参考。

第十一批覆盖 Linux 当前安装的 12 个公开扩展包，以及 Windows 当前安装的 208 个公开扩展包中的 19 个。覆盖按包内已有正式课程计数。

默认验收会记录需要本机服务的课程。启动[专用 RabbitMQ 实例](../examples/learn/extlibs/rabbitmq/README.md)后，用 `--with-local-services` 将它们加入验收。

```sh
python -X utf8 tools/check_learning_examples.py --aot --with-local-services --lesson extlibs/rabbitmq/01_empty_queue.xl --lesson extlibs/rabbitmq/02_publish_and_ack.xl
```

第十二批把正则查找与命名捕获、模板填值与列表渲染、控制台日志筛选与 JSON 记录分别安排成短课。[标准库专题对照](../examples/learn/stdlib/legacy-topics.md)串起当前课程和 Windows 发行目录中的旧专题。旧正则脚本仍保留早期接口，当前编译器会报告部分符号缺失。Windows 和 Linux 上的正则课程均使用当前的 `Regex` 和 `RegexMatch` 接口。

本批验收期间，Linux 发行目录新装了 MongoDB 和 MySQL 扩展，公开扩展包总数增至 14 个。两种数据库的实时课程待独立本机实例验收。

第十三批加入两条数据库入门路线。[MySQL](../examples/learn/extlibs/mysql/README.md)先读取查询结果，再用 `?` 绑定带引号的文本。[MongoDB](../examples/learn/extlibs/mongodb/README.md)先运行 `ping`，再把按 ID 查询的结果读成 JSON，比较命中和无结果的情形。两条路线均使用专用本机实例，默认课程验收会列出服务前置条件，需要时用 `--with-local-services` 和 `--lesson` 选择相应课程。

第十四批加入[本机 PostgreSQL 练习](../examples/learn/extlibs/postgresql/README.md)，依次读取结果、绑定可空参数、实测事务回滚并读取 SQLSTATE。包内 `examples/query.xl` 仍可用于查阅关闭连接后读取结果的用法。

本批使用同一个独立实例验收。Windows 通过验证主机名的 TLS 回环连接，Linux 通过私有 Unix 套接字连接。盘点时扩展课程覆盖 Windows 当前安装的 22/208 个公开包和 Linux 的 15/15 个。

第十五批在 Windows 加入五组本机练习。配置路线用 dotenv 与 JSON5，版本路线用 SemVer，文本路线用 Diff 与 Tabulate。[旧扩展库专题对照](../examples/learn/extlibs/legacy-topics.md)把五份原版脚本与更新后的短课、包内深入范例对应起来。

第十六批先在标准库练习追加 Buffer 与取出独立的字节值，再在 Windows 练习 BSON 文档、CBOR 整数、MessagePack 数组与二进制值。Gzip 从内存文本推进到文件往返，Brotli 从字节往返推进到限制解压输出。旧专题对照新增五份原版入口。

第十七批把旧语言课中的短路、位标志、空赋值、安全索引和 `finally` 拆成独立练习，并加入调度普通函数、捕捉 `await` 错误。标准库从内存流的定长读取、逐行读取和有限复制走到异步文件读取与内存资源挂载。旧标准库专题对照补上 IO、异步文件和 VFS 的入口。

[原版语言教程对照](../examples/learn/language/legacy-topics.md)为 13 份 Windows 原版课提供逐课链接。原版教程索引中也可以直接打开这份对照。

第十八批在 Windows 加入查找、缓存和统计路线。先练 LRU、SkipList 与 RTree，再观察一致性哈希新增节点时的路由变化，最后比较 HyperLogLog 的调用次数和去重估计值，通过 Statistics 读出不同统计量。[旧扩展库专题对照](../examples/learn/extlibs/legacy-topics.md)新增六份原版脚本的对应入口。

第十九批把 XML 节点编辑、按事件扫描、RSS 订阅源、iCalendar 日历、Plist 属性列表和 Markdown 渲染分成独立课例。XML SAX 的文件课会关闭事件读取器并清理临时目录，其余练习直接使用内存数据。旧扩展库专题对照补上六份原版文档范例。

第二十批加入 Unix 毫秒、固定偏移、单调截止点、子进程退出码与并发通道。WebSocket 路线从内存帧头和升级校验延伸到掩码、关闭载荷和本机回环消息。回环课经实际 TCP 交换 HTTP 升级请求和应答，再交接连接，按消息结束事件收齐回声。

第二十一批加入颜色和图像路线。课程用程序生成的像素或小图学习颜色、解码、编码、缩放、感知指纹和 OpenCV 图像操作。OpenCV 的本机运行与独立程序均使用 Windows 发行包自带的桥接库，运行路径见课程说明。旧扩展库专题对照补上六份原版图像范例。

第二十二批加入本地化与文本路线。用固定词表练习拼音查找，用文字线索推断语言，再按界面语境选择译文。金额课展示最小货币单位的显示和整数比例舍入，字幕课从读取时间与正文推进到延后起止时间。十课只用内存数据，适用于带对应扩展包的 Windows 发行目录。旧专题对照补上五份入口及包内深入范例。

第二十三批把原版教程中的九项语法单独成课。先写中文变量标识符和多行文本，再用表达式选择值、判断数组成员和退出两层循环。函数路线补入块体匿名函数、两个类型参数与动态函数值，多文件路线旁补上函数文档块。原版教程对照更新了对应的短课和深入练习。

第二十四批把拆行、拼接字段、格式化编号和百分比分成短课，再练习解析、写出和校验 JSON Lines。综合课用配套工单文件把记录验证和占比格式化连在一起，也给出输入错误、空文件和退出状态的练习。验收在隔离目录中使用随课分发的 `.jsonl` 文件。

第二十五批加入文本检索与整理路线。先区分整词查找与前缀计数，再定位一个或多个关键词的字节范围和跨块命中。模糊检索分别演示编辑距离与候选评分，可读标签课处理重名，编码课分别观察猜测等级、字节序标记和正文校验。十课使用 Windows 发行目录中的五个扩展包，旧专题对照新增五份入口。

第二十六批把 HTTP 扩展拆成地址与请求参数、正文、表单与本机交换。Windows 上共有十四课，分属九个 `xhttp` 包。最后一课用标准库 TCP 传输实际的 multipart 表单，按 Content-Length 读取完整正文后取出字段，并用 HTTP 应答确认接收。[HTTP 扩展路线](../examples/learn/extlibs/xhttp/README.md)对照六份原版应用脚本，并记录当前 `xhttp.client`、`xhttp.body_file` 的导入限制。

第二十七批将 Bz2、LZ4、LZMA、Miniz、Snappy 和 TAR 的原版范例拆成十二个 Windows 短课。路线从 UTF-8 和二进制数据往返推进到串联成员、分段输入、截断与输出限额。TAR 两课先读带路径的条目，再在临时目录保存 gzip 压缩归档并查找其中一项。旧扩展库专题对照补上六份入口。

第二十八批在两平台展开标准库的数值路线，共十四个短课。先练整数商和余数、带位宽的解析及取整，再用绝对和相对容差、角度与距离处理测量值。进阶课拆解浮点数并复现伪随机序列，综合课用命令行输入核对距离，同时处理无效参数和溢出。标准库专题对照补上 CRT 数学、数值解析及两份随机数范例。

第二十九批在 Windows 将整数集合、概率筛查、空间网格和图拆成十课。用 Roaring 求精确交集，用 Bloom 与原始记录对照一次可复现的误判，并在 Cuckoo 删除前确认键确实插入过。Geohash 课读出粗细网格与跨经度边界的邻格，Graph 课分别按边数和权重求解。旧专题对照补上五份入口。

第三十批在两平台新增十三个并发课例。从线程退出值和事件通知开始，练习用互斥锁、原子操作、信号量和线程局部值管理状态。任务路线补充 Future、Promise、任务组与工作池，通道路线演示取消和关闭后的排空。最后用有界通道把多项任务交给线程汇总，再收回结果。

第三十一批在 Windows 加入十一课。HTML5 短课使用文本转义和空元素规则，CSS 短课读取声明并处理注释。随后读写 Sitemap 和索引、比较 robots.txt 规则、查找 XML 后代。EPUB 两课在临时目录生成电子书，读回元数据、导航和章节正文。旧专题对照补上五份入口。

第三十三批从语言速查范例拆出十四个两平台短课。先用顶层语句、数组编辑、集合交集、动态类型判断和 union 学习基础语义，再练习泛型约束、错误分类、属性和继承。对象课对照共享引用、浅复制与深复制，异步课逐项读取生成器。新增的速查对照把二十六份原版脚本和逐课入口连起来。

第三十四批增加十一课。对象章节用动态字段、运算符协议和泛型迭代器接上容器路线，再用嵌套对象往返、字段重命名和省略说明持久化。C 混编章节分别练习原生可变参数、借用句柄和转交字符串所有权。另用两个 xlang 类型标签练习静态指针检查。Windows 的三十八份旧语言速查脚本均已有逐课入口。

第三十五批增加十九个标准库短课。集合路线从删除字典键、排序和二分查找推进到栈、有序映射和队列状态。文本和字节路线分别核对 ASCII、UTF-8 与 UTF-16，结构化路线分块写入 JSON 并读出 XLON 特有的值。其余短课演示分段散列与校验、空环境变量和 Xid 的两种表示。标准库对照新增十五份原版脚本的入口。

第三十六批增加十四个文件、终端和进程课例。文件练习包含原子替换、异步偏移读取、句柄转交、目录遍历和挂载文件。进程练习从给子进程输入数据推进到管道失败定位与信号回调。终端输出课分别校验标准输出和标准错误，课程目录可通过 `stderr` 字段声明预期的错误流内容。标准库对照新增十三份原版脚本的入口。

第三十七批增加七个网络与 TLS 课例。网络课演示异步解析数字地址、找到系统回环接口并等待引擎退出。TLS 课依次练习证书名称校验、取出 ClientHello、在内存中传递握手记录和通过验证身份的回环连接传输数据。五份原版网络脚本均已建立课程入口。

第三十八批增加十八个 Windows 扩展库短课，涉及 CRC32、Murmur3、xxHash、MD5、BLAKE2、BLAKE3、SHA3、SipHash128 和 Argon2。课程从文件校验与散列表示推进到取消或限制文件读取、比较输出长度、核对认证标签与密码记录。旧扩展范例对照补上十七份原版脚本的入口。这九个包当前随 Windows 发行目录提供。四个流式课例在 `main` 中管理散列对象，使其在独立程序关闭运行时前释放。

第三十九批增加十八个 Windows 短课，涵盖十个扩展包。文本路线从 UTF-8 计数、参数引号和 HCL 查询推进到 XRegex 回调与模式集合。数值路线先换算单位、比较统计量，再验证矩阵的逆与浮点环境的恢复。ICU 和 Jieba 课例使用当前包中的编码宽度和码点计数接口。旧扩展范例对照补上十一份原版脚本的入口。

第四十批增加十四个 Windows 短课，涵盖八个扩展包。二维码与条码路线从版本、校验位和保护条推进到写出 SVG。字形课使用包内 DejaVu 字体子集测量前进量、栅格化和检查码点覆盖。其他课例读取当前图形与文档包提供的度量或单位换算结果。旧扩展范例对照补上八份原版脚本的入口。

第四十一批增加十三个音频课例。三门 XGE 课从程序生成的双声道 PCM WAV 开始，练习内存解码、写出后读回与限制解码大小，在 Windows 和 Linux 运行。十门 Windows 课使用 Libsndfile、Opus、PortAudio、SoX 和 TagLib 的参数查询与校验接口。发行目录中的 XGE 原版音频入口指向新课程。

第四十二批增加十六个 Windows 报文课例，涵盖七个扩展包。课程从 CAN 字段、DNS 标签和 NTP 时间戳开始，进到 Modbus 只读请求、FIX 校验和、CoAP 确认应答以及 MQTT 发布与确认。MQTT 收发在本机回环完成。CoAP 路线使用已验证的单段路径，并记录多段路径的现行编码限制。旧扩展范例对照新增八份原版脚本的入口。

第四十三批增加十五个本地存储和数据表示课例。两平台使用临时 LevelDB 数据库区分含零字节的键，并在关闭 RocksDB 后读回程序持有的值。Windows 的 SQLite 路线将提交后重开、回退到保存点和写入失败后回滚拆成三课。其余 Windows 课例使用当前发行包的接口练习 Memcached 消息分帧、etcd 键与端点表示、LMDB 记录与页数、FlatBuffers 布局和 HNSWLib 向量距离。全部课例可在本机独立运行。旧扩展范例对照新增九份原版脚本的入口，并记录两个原版持久化示例需要的 `XLANG_KV_PATH`。

第四十四批增加十七个 Windows 课例，覆盖九个扩展包。调度路线从验证 cron 表达式推进到查找下一整分钟和区分有效规则与可达日期。文件与服务路线轮询临时文件变化，管理前台服务 PID 文件和停止请求，并启动子进程验证实例锁的竞争与交接。状态与监控路线读取本进程和本机内存、渲染进度条，生成指标文本和跨度测试数据。旧扩展范例对照新增九份入口。当前 Linux 发行目录缺少这些扩展包。

第四十五批增加十六个 Windows 课例，覆盖十一个扩展包。课程从比较 UTF-8 字节、码点和分段计数开始，再练习归一化、距离与相似度评分、召回估算和合页损失。张量路线从卷积输出宽度、运算量和字节数推进到 [ONNX Runtime](../examples/learn/extlibs/onnxruntime/README.md) 实际推理。三个 ONNX 课例自带最小 Identity 模型，分别检查模型声明、读取非零推理结果和修正错误的输入形状。旧范例对照增加十一份入口。这些扩展包当前随 Windows 发行目录提供。

第四十六批增加十八个课例。两平台的 Redis 课程分别解码空正文与空值，并通过回环用真实客户端收发含零字节的 ECHO 数据。Windows 的 Memcached 课通过回环核对空值和缺键，共享内存课从打开映射推进到快照和父子进程交接。其余 Windows 课程使用包内辅助函数读取消息边界、校验名称和解析固定的发现报文。旧扩展范例对照新增九份原版入口，并补全 Memcached 和 Linux Redis 的对应短课。

第四十七批在两平台增加十二个图形短课。XGE 练习组合二维变换和往返 SVG 路径。XGE3D 从大世界坐标和屏幕射线推进到父子节点与碰撞查询。XUI 用无窗口控件树执行列布局和指针派发，再读取受约束的内容大小并复用测量回调。两平台的图形原版索引均可进入对应短课，共补上十四份原版脚本的课程入口。

第四十八批增加十九个 Windows 课例，覆盖八个扩展包。从读取 UTF-8 长度、C 字符串边界和括号深度开始，再核对 Git blob ID。文件路线通过随课分发的 JSON 逐步读取 Terraform 状态，并在临时目录练习 netrc 转义和错误诊断。Docker 与 Kubernetes 课使用固定参数和状态记录，COM 课调用已注册的本机字典对象。旧扩展范例对照新增七份入口。cString 的报告课还演示如何显式转换原生 `c_size` 后再格式化，以适应当前运行时。

第四十九批增加十九个数据存储和服务协议课例。两平台用临时数据库练习 LevelDB 的独占创建和 RocksDB 中 JSON 记录的持久化。Windows 的 SQLite 路线加入库存汇总、左连接和分页参数。ClickHouse、InfluxDB、TDengine、Neo4j、MinIO、LDAP 和 SNMP 各有两节离线课，使用发行包构造短报文、查询文本或地址，或读取样本的字段。旧扩展范例对照补上这七个包的原版入口。

第五十批在两平台增加十四节 XGE 无窗口短课。从读取矩形边界和验证三角形命中开始，再练习嵌套场景坐标、形状引用和路径快照。SVG 课依次测量画布与内容、改变副本尺寸和移动命名元素。图像课从读取内存中 PNG 的尺寸推进到像素副本与透明度预乘。两平台的 XGE 对照表各补上十二份原版范例的课程入口。

第五十一批增加十一节 XGE 短课。先手动派发帧回调，再练习窗口标题、后端能力和局部纹理更新。桌面课程从一帧自动退出开始，逐步清除离屏目标、只画一个像素并读回纹理绘制的结果。Windows 另有一课使用隐藏的 OpenGL 上下文。Linux 发行包目前不含 EGL，桌面课程使用 Xvfb 和 Mesa 软件渲染验收。默认验收会记录需要图形后端的课程，按[渲染路线](../examples/learn/extlibs/README.md#桌面绘制与离屏目标)准备环境后，可以用 `--with-graphics` 加入这些课程。

第五十二批在两平台增加十六节 XGE 输入与宿主短课。从读取按键队列、重试输入法缓冲区和区分动作状态开始，再练习触点坐标、拖放类型和手柄快照。最后通过场景栈、诊断回调、内存资源和帧请求，练习宿主与引擎之间的交互。课例使用固定输入，运行时无需窗口或实际输入设备。两平台各补上十一份原版范例的入口。

第五十三批在两平台增加十七节粒子短课。二维路线从曲线、颜色和发射定义开始，随后核对容量、固定步、暂停、到期与碰撞。两种效果可共用一份定义并在不同位置启动。绘制课在桌面后端只画一颗粒子，并从离屏目标读回背景与中心像素。三维路线练习容量、自然到期及可在模拟结束后继续读取的公告板几何。两平台各补上五份原版粒子范例的入口。

第五十四批为 Windows 发行包增加十五节传输和正文短课。HTTP 路线加入内存文件正文、独立读游标、流关闭和失败、identity 解码和二进制表单部分。xmail 路线先验证地址并处理 MIME，再通过课程内的本机对端练习 SMTP、POP3 和 IMAP。当前 `xhttp.body_file`、`xhttp.client` 和 `xws` 的导入错误在[发行包导入状态](../examples/learn/extlibs/xhttp/README.md#发行包导入状态)中列出。Linux 当前没有安装这组新增课程所用的包，标准库 HTTP 和 WebSocket 本机课程继续可用。

第五十五批为八个 Windows 扩展包增加十七节课。终端和布局组练习进度范围、矩形面积、透明度、像素前缀与顶点字节宽度。WebView 两课处理固定文本，剪贴板课只查询标准格式名。六节 UI Automation 课用程序自己创建的窗口核对元素、复选框和定位器范围，验收时用 `--with-graphics` 启用。原版扩展范例对照增加九个入口，并记录当前 `xge_shape_ex` 的原生依赖版本差异。

第五十六批为六个 Windows 扩展包增加十八节课。CLIP、Llama 和 Whisper 从固定向量、分数、模型参数和语音时间轴入手。[图像推理、文字识别与局部特征](../examples/learn/extlibs/rapidocr/README.md)使用小型 ONNX 模型核对 DINOv3 的通道、维数和输入名，用发行包权重识别 RapidOCR 练习图，再用九对预设特征核对 XFeat 的平移和查询复用。独立程序按包的实际布局读取 ONNX Runtime、OpenCV 与识别权重。Linux 当前未安装这六个包。

第五十七批为五个 Windows 扩展包增加十六节课。PKCS 练习 DER 整数、OID、序列偏移与 SET OF 排列。TOTP 使用公开测试向量核对时间步、前导零和验证窗口。Passkey 从 COSE 编号推进到认证器标志和验证选项。Vault 按版本构造路径和正文，XACME 核对按 CA 区分的本地账号记录与内存 DNS 回调。Linux 当前未安装这五个包。[DER 编码、认证数据与账号存储](../examples/learn/extlibs/xacme/README.md)

第五十八批为七个 Windows 扩展包增加二十四节课。[模拟设备](../examples/learn/extlibs/gpio/README.md)练习 GPIO 电平和 USB 控制报文。[协议路线](../examples/learn/extlibs/pcap/README.md)从 PCAP 首部、FTP 应答和 RTMP 事件，推进到 SOCKS5 的本机报文交换和 XSSH 增量解析。旧扩展范例对照补上七个入口。Linux 当前未安装这七个包。

第五十九批为六个 Windows 扩展包增加二十三节课。XBot 和 OP 从坐标、结果对象和本机状态入门，XBot Agent 练习本地函数、JSON 参数、策略与执行日志。火山引擎三个包用固定数据练习查询编码、签名预览、云手机响应和 STS 凭证字段。旧扩展范例对照补上七个入口。Linux 当前未安装这六个包。[坐标、结果与本地工具](../examples/learn/extlibs/xbot/README.md) · [云 API 查询、签名预览与响应](../examples/learn/extlibs/volc-core/README.md)

第六十批在 Windows 和 Linux 增加十七节 XUI 编辑器短课。从 UTF-8 字节、行列和选区起步，逐步练习编辑组、查找、两文档提交、过期版本与后台准备。之后核对折叠、词法标记快照、搜索高亮和诊断范围。课例无需窗口或字体，两平台各补上十五个原版入口。[XUI 代码编辑器的文档、选区与批处理](../examples/learn/extlibs/xui/code-editor/README.md)

第六十一批继续拆分 XUI 编辑器，新增十七节 Windows 和 Linux 短课。从可见行、光标坐标和页边栏推进到主题、快捷键、自定义命令和语言服务。补全和悬停使用固定规则，并在关闭编辑器后读回悬停快照。两平台各补上十七个原版入口。[XUI 代码编辑器课程](../examples/learn/extlibs/xui/code-editor/README.md)

第六十二批在两平台增加十二节标准库综合应用课。先验证命令行与 JSON 设置，再从一条带引号的 CSV 记录、固定格式的日志和一个资源文件走到对应的完整报告。最后练习逐字节核对备份、生成 HTML 与本地通知，以及原子更新待办文件。九份 Windows 原版综合应用已有课程链接。 [综合应用路线](../examples/learn/stdlib/22-applications/README.md) · [原版综合应用对照](../examples/learn/stdlib/legacy-apps.md)

第六十三批在两平台增加十五节语言短课。从分隔语句、嵌套注释和日期字面量，推进到多层循环、同签名函数数组、泛型重载、可空值收窄和穷尽匹配。文档块的调用示例与实际运行的语句一起练习。Windows 的十三个功能套件脚本和 Linux 的一个并发回归脚本已有课程链接。 [语言路线](../examples/learn/language/README.md) · [Windows 功能套件对照](../examples/learn/language/regression-topics.md) · [Linux 功能套件对照](../examples/learn/language/regression-linux.md)

第六十四批在两平台增加十三节 XGE3D 课。先读网格包围盒和索引，再对照修改前后的几何和材质，逐步练习保留纹理、克隆节点数据、分步清理子树、共享公告板与解码配额。最后用两份蒙皮快照观察关节位移。课程使用 CPU 数据，两平台各补上九个原版脚本的对应入口。 [XGE3D 课程](../examples/learn/extlibs/xge3d/README.md) · [原版对照](../examples/learn/extlibs/xge3d/legacy-topics.md)

第六十五批在两平台增加十四节 XGE3D 模型、动画与地形课。三份内嵌缓冲区的 glTF 素材支持文件与字节加载、路径缓存、源节点映射、分步实例化和带解析回调的场景数据。动画课读取轨道，核对线性插值、循环与停尾。模型回收课在桌面 OpenGL 上验证操作预算。两平台各补上八个原版脚本的课程链接。 [XGE3D 模型课程](../examples/learn/extlibs/xge3d/README.md#模型加载与场景实例)

第六十六批在两平台增加十一节 XGE3D 桌面渲染课。从执行一帧、读取目标像素和调整尺寸开始，再练习把颜色附件用作纹理、替换公告板提交、为不同公告板指定贴图、绘制调试线和按相机朝向读取天空立方体。两个发行目录中的二十八个原版 XGE3D 脚本均已有逐课入口。 [桌面渲染课程](../examples/learn/extlibs/xge3d/README.md#桌面渲染与资源回收)

第六十七批加入十四节 XUI 选择与数值控件课。先用程序初值和合成点击观察复选框、卡片与开关，再练习互斥单选和按业务编号恢复下拉选择，最后核对滑块比例、端点、数字步进和进度文字。两平台各补上十一份原版脚本的课程入口，Windows 另补上十份控件图册副本的对照。 [XUI 选择与数值控件](../examples/learn/extlibs/xui/control-states/README.md)

第六十八批在两平台增加十五节 XUI 数据视图课。先用固定数据练习单选、多选、虚拟行和禁用行，再区分树的可见行与节点编号，最后练习表格列宽、单元格选择、适配器刷新、格式化和写回。两平台各补上十一份原版脚本的逐课入口，Windows 另补四份图册副本。 [XUI 列表、树和表格](../examples/learn/extlibs/xui/control-states/README.md#列表与多选)

第六十九批在两平台增加十五节 XUI 库存格和属性表课。先写入物品、核对当前槽位和选择通知，再练习查询、命中、滚动、跨槽移动、快照和样式。属性表从按名称查找和展开分组走到类型读取、编辑校验与写回。两平台各补上八份原版脚本的逐课入口，Windows 另补两份控件图册副本。 [XUI 库存格和属性表](../examples/learn/extlibs/xui/control-states/README.md#库存格)

第七十批在两平台增加十四节 XUI 文档模型课。先从 Markdown 和段落节点读取文字，观察事务中止与快照版本，再练习查找、带标题的链接、文字属性、HTML 导出与独立恢复。进阶课涵盖索引取消、UTF-8 源码修补、分块发布、撤销和 CommonMark 格式损失。两平台各补八份原版脚本对照，Windows 另补一份图册副本。 [XUI 文档模型](../examples/learn/extlibs/xui/document-model/README.md)

第七十一批在两平台增加十二节 XUI 文档视图与编辑器课。从持有和切换文档、识别控件类型推进到显示与源码模式、字节选区、只读命令和编辑事件。布局课核对选区矩形、根据坐标反查文本，以及用本地字体完成解析。两平台各补四份原版脚本对照，Windows 另补图册和无窗口目录中的两个入口。 [XUI 文档视图与编辑器](../examples/learn/extlibs/xui/document-view/README.md)

第七十二批在两平台增加十二节 XUI 文档图片课。通过原生代理创建并读回内存中的 RGBA 表面，读取本地 PNG，登记并查询 Markdown 引用的资源，再核对表面保留、同名替换与像素上限。异步课拆开了轮询、发布、取消、名称重用和解码失败。两平台各补六份原版脚本对照，Windows 另补一个图片图册入口。 [XUI 文档图片](../examples/learn/extlibs/xui/document-images/README.md)

第七十三批在两平台增加十节 XUI 公式、图示与 HTML 课。先保存源码、比较 Markdown 方言和转义导出，再计算公式占位、编写测量回调和复算布局。最后探测默认包的浏览器限制，并核对普通布局和文档源码。两平台各补四份原版脚本对照，浏览器绘制仍需文档列明的可选组件。 [XUI 文档中的公式、图示和 HTML](../examples/learn/extlibs/xui/document-objects/README.md)

第七十四批把五节既有 Graph 与 Linalg 课程纳入 Linux，并在两平台增加十一节短课。图算法从不可达、邻居和遍历推进到拓扑顺序、循环依赖、连通分量和 JSON。线性代数补上点积、叉积、零向量、插值和大数外推。Linux 的两份原版 Graph 脚本已有逐课对照，Windows 补入此前缺少的基础脚本。 [Graph 图算法](../examples/learn/extlibs/graph/README.md) · [Linalg 向量与矩阵](../examples/learn/extlibs/linalg/README.md)

第七十五批在两平台增加十三节 XUI 终端课。从网格、回车、宽字符和组合符开始，练习改变颜色、读选区、定位搜索结果和滚动历史。进阶课读取 Sixel 回调、用进程内会话回显文字，并核对括号粘贴传递的字节。各课无需窗口。两平台各补六份原版脚本对照，Windows 另补一个终端图册入口。Linux 发布目录顶层三个原版脚本也补了逐课入口，涵盖 C 导出、复制和深克隆、文件系统。 [XUI 终端](../examples/learn/extlibs/xui/terminal/README.md) · [Linux 根级原版范例](../examples/learn/legacy-linux-root.md)

第七十六批将两节 Shellwords 基础课纳入 Linux，并在两平台新增七节。读参数时依次观察片段拼接、转义、续行和错误恢复，再把数组写成 POSIX 参数文本和为 Windows CRT 编码单个路径。两平台原版脚本补上 CRT 独立短课入口，包内两篇进阶范例列在章节末尾。 [Shellwords 命令行参数文本](../examples/learn/extlibs/shellwords/README.md)

第七十七批在两平台新增九节标准库嵌入课。先运行固定的 xlang 源码，再传参数、定位相对脚本和读取编译诊断。C 子程序的路线从读取返回值走到设置宏、传递 `argv`、挂载内存源码以及构建独立程序。Windows 的五份原版嵌入脚本补上逐课入口。 [嵌入 xlang 和 C](../examples/learn/stdlib/23-embedding/README.md) · [Windows 原版范例](../examples/learn/stdlib/23-embedding/legacy-windows.md)

第七十八批将两节 FIX 基础课纳入 Linux，并在两平台新增十节。从可见分隔符、正文字节数和校验和起步，练习保留字段顺序与原文、隔离长度和标签错误，再完成一条离线应用报文的构建和解析。两平台原版脚本都接入这条路线。 [FIX 报文编解码](../examples/learn/extlibs/fix/README.md)

第七十九批将两节 INI 基础课纳入 Linux，并在两平台新增十四节。从全局键、类型转换和重复键规则起步，练习跨节引用、循环恢复、限额内更新、多行值及临时文件写回。两平台的原版脚本都补了逐课入口。 [读取和更新 INI 配置](../examples/learn/extlibs/ini/README.md)

第八十批将两节 SRT 基础课纳入 Linux，并在两平台新增十四节。从多行正文、毫秒时间和重新编号开始，练习识别无效时间轴、读写 WebVTT 标识及设置，最后完成整轨平移和按时刻查找字幕。两平台的字幕组合范例都接入了逐课入口。 [SRT 与 WebVTT 字幕](../examples/learn/extlibs/srt/README.md)

第八十一批在两平台新增十四节 XGE 字体课。从字体面、字号与共享句柄开始，读取轮廓和 CPU 位图，再练习内存 XRF、加载回调、连字光标、UTF-8 簇及自定义 Emoji。两平台各补七份原版脚本对照。 [XGE 字体与文字成形](../examples/learn/extlibs/xge/fonts/README.md)

第八十二批将五节 XML SAX 与 Sitemap 基础课纳入 Linux，并在两平台新增十七节。先通过事件读取属性、命名空间和正文，练习提前关闭、错误定位与字节限额，再按根元素读写站点地图及索引、核对本地 robots.txt 规则。最后从 XML 目录的事件生成站点地图。 [XML SAX 流式读取](../examples/learn/extlibs/xml-sax/README.md) · [站点地图与 robots.txt](../examples/learn/extlibs/sitemap/README.md)

第八十三批将两节 iCalendar 基础课纳入 Linux，并在两平台新增十四节。先练习转义、UTF-8 折行和全天日期，再读取时区标识、待办、重复规则与分类属性。最后从错误输入恢复，按日期筛选事件，并把生成的日历保存到临时文件再读回。 [iCalendar 日历与待办](../examples/learn/extlibs/ical/README.md)

第八十四批在 Windows 新增十六节压缩与归档课。从读取 Gzip 时间戳和比较增量接口开始，再练习串联帧、截断检查、输出限额与取消后重试。ZIP 和 TAR 短课加入条目注释、提取覆盖和按文件头识别压缩格式。Windows 原版压缩与归档目录下的十九份脚本均有课程入口。 [压缩与归档](../examples/learn/extlibs/compression/README.md)

第八十五批将四节 RSS 与 XML DOM 基础课纳入 Linux，并在两平台新增十八节。DOM 课程从混合节点和限定名推进到移动、跨文档重建、错误定位与文件读写。订阅源课程练习 RSS 分类、Atom 链接与作者，最后从选中的 XML 记录生成 RSS。 [XML DOM 文档树](../examples/learn/extlibs/xml-dom/README.md) · [RSS 2.0 与 Atom](../examples/learn/extlibs/rss/README.md)

第八十六批在两平台新增十一节 XGE 短课。从内存图像回调、文件轮询和请求重置开始，接着观察纹理上传前后的状态，在离屏目标读回颜色，并按像素比较九宫格拉伸与平铺。另有两节分别练习着色器源码拼接和索引缓冲区更新边界。两平台各补五份 XGE 原版范例的课程链接。 [XGE 图像、纹理与绘制](../examples/learn/extlibs/xge/image-loading/README.md)

第八十七批在两平台新增十五节 XUI 短课。课程覆盖标签页的内容和删除、面包屑编号、分页通知、折叠分区、轮播和级联路径，随后练习可访问角色、动作及状态修订号。两端各补九份原版范例对照，Windows 另补七份图册副本。 [XUI 导航和页容器](../examples/learn/extlibs/xui/control-states/README.md#导航和页容器)

第八十八批将 EPUB、Terraform State 和 Statistics 的八节现有课纳入 Linux 发行课程目录。两端重验课程的固定输出，Linux 补上三份对应原版和一份串口回环原版的逐课对照。 [Linux 原版扩展范例对照](../examples/learn/extlibs/legacy-linux.md)

第八十九批在两平台新增十五节运行基础课。从平台、进程 ABI 和在线逻辑处理器起步，再读取内存快照、大小类和受限报告。对象池练习依次覆盖构造、重复持有、清理、最后引用、混合类型和工厂失败。Windows 的三个 `foundation` 原版脚本新增逐课对照。 [运行环境、内存诊断和对象池](../examples/learn/stdlib/24-runtime-foundations/README.md)

第九十批在两平台新增八节编译包课。先从源码包调用 xlang 和 C 函数，再注册预编译包、核对上下文的导入和共享状态，最后用独立宿主启动外部脚本。后六节使用 `--aot` 纳入验收。Windows 的三份原版脚本已有逐课对照。 [编译包课程](../examples/learn/stdlib/25-compiled-packages/README.md)

第九十一批在两平台新增十四节 XUI 流程图与工作流短课。从节点、端口和连线开始，练习配置快照、撤销、坐标换算和画布命中，再按节点配置重建动态端口并发布诊断。两平台各补五份原版脚本的逐课入口。 [XUI 流程图与工作流](../examples/learn/extlibs/xui/flow-workflow/README.md)

第九十二批在两平台新增六节项目模板短课。从按字段报告错误、查找入口和选择可选文件开始，再生成带引号的源码并在内存中运行。Windows 原版欢迎工程模板补上逐课入口。 [项目模板与生成计划](../examples/learn/stdlib/26-project-templates/README.md)

第九十三批将两节 JSON Patch 现有课纳入 Linux 目录，并在两端新增十二节短课。从指针转义、空值和缺失字段练到数组插入、移动、复制和修订号校验，再比较合并删除和数组替换。两端各补一份原版专题脚本的对照。 [JSON 指针、补丁和合并](../examples/learn/extlibs/json-patch/README.md)

第九十四批在 Windows 新增二十一节数据格式课。CSV 从带引号的记录、表头和快照走到放弃、提交和限额。TOML 区分四类日期时间，练习错误位置、输出边界及文件往返。Windows 的四份原版脚本补上对应短课。 [CSV 课程](../examples/learn/extlibs/csv/README.md) · [TOML 课程](../examples/learn/extlibs/toml/README.md)

第九十五批将两节 CBOR 基础课纳入 Linux，并在两平台新增十二节短课。先对照整数和 UTF-8 的编码字节，再往返字典、数组和原始二进制，最后分开检查十六进制输入、报文边界、重复键和空值。两平台的 CBOR 原版均可按这些主题逐课练习。 [CBOR 课程](../examples/learn/extlibs/cbor/README.md)

第九十六批将两节 MessagePack 基础课纳入 Linux，并在两平台新增十四节短课。课程先比较整数宽度、文本与字节类型和字典顺序，再检查截断扩展，逐步读取三种时间戳和分段到达的记录。两端原版脚本都可从相应短课进入。 [MessagePack 课程](../examples/learn/extlibs/msgpack/README.md)

第九十七批在两平台加入两节错误处理课。先用单参数 `catch` 读取任意异常的种类和消息，再用分类分支处理已知错误，把其余异常交给最后的通用分支。另对二十四节标准库和扩展库课逐一测出实际异常类别，再改用对应的分类捕获。 [错误处理课程](../examples/learn/language/README.md#错误处理)

第九十八批将两节 BSON 基础课纳入 Linux，并在两端新增十六节短课。先核对文档头和嵌套字段，再读取整数、浮点数、日期和字节。随后比较单文档与连续文档的读取，观察 ObjectId 的字符串投影，最后练习保存、加载和替换文件。 [BSON 课程](../examples/learn/extlibs/bson/README.md)

第九十九批新增十六节文本处理课。ANSI 从样式复位和颜色参数走到组合符列宽、对齐和提取明文。Chardet 从字节顺序和空输入走到校验 UTF-8 及读取带 BOM 的文件。vCard 和 YAML 各增加一节，分别生成多个邮箱字段、保留 YAML 引号值中的井号。Windows 的四份原版脚本补上短课入口。 [ANSI 课程](../examples/learn/extlibs/ansi/README.md) · [Chardet 课程](../examples/learn/extlibs/chardet/README.md)

第一百批在 Windows 新增二十二节算法课。Aho-Corasick 从排序结果、即时回调和字节偏移推进到重叠替换、按标量遮盖、暂停恢复和分块字节预算。Bloom 从核对候选命中推进到独立副本、状态恢复、兼容合并和计数版逐次删除。两个基础原版新增逐课入口，两个完整原版补上对应的深入短课。 [Aho-Corasick 课程](../examples/learn/extlibs/aho-corasick/README.md) · [Bloom 课程](../examples/learn/extlibs/bloom/README.md)

第一百零一批在两端新增二十节 CLI 和串口课。命令行路线从短旗标、默认值和分隔符走到错误结果、用法生成与实际传参。串口路线从端口属性和 UTF-8 字节数走到短写重试、分段解码和缓冲区生命周期。Windows 的两份原版补上逐课入口，Linux 的三份相关原版补上深入短课。 [CLI 课程](../examples/learn/extlibs/cli/README.md) · [串口课程](../examples/learn/extlibs/serial/README.md)

第一百零二批将两节 HCL 基础课纳入 Linux，并在两端新增十四节短课。路线从缺省值、显式零值和空字符串推进到块标签、注释原文、括号配对与整份输入校验。Linux 原版新增短课入口，Windows 对照也补齐了块标签与转义课。 [HCL 课程](../examples/learn/extlibs/hcl/README.md)

## 两平台覆盖核对

在两平台发行目录都就绪后，从仓库根目录运行库存工具。

```sh
python -X utf8 tools/learning_inventory.py --report build/learning-examples/coverage.json
```

报告列出三条路线的课程数、各包的版本和课程、缺失的前置文件，以及每份旧脚本的逐课链接。它遍历各平台 `examples/` 的旧目录与根级脚本，并检查对照表中的课程路径。`legacyCrosswalk.unmapped` 按目录列出仍无课程链接的脚本，`courseAvailability` 列出其他平台的课程、本机服务、图形后端、独立程序模式和包输入问题，`recordedLegacyCheckFailures` 保留已有的编译失败证据。

工具按 SHA-256 核对交付索引、课程文件和记录的运行时输入。`qualificationEvidence` 给出已有验收次数、变化的文件和回执统计差异，重新运行课例使用 `check_learning_examples.py`。旧脚本链接指向可先学习的能力，仍可在专题对照中继续查阅原版的深入内容和特定运行条件。

| 本地发行目录 | 语言特性 | 标准库 | 扩展库课程 | 有课的公开包 | 旧脚本已链接 / 总数 |
| --- | ---: | ---: | ---: | ---: | ---: |
| Windows x64 | 110 | 175 | 1516 | 204 / 208 | 806 / 806 |
| Linux x64 | 110 | 175 | 1059 | 44 / 44 | 334 / 334 |

课程数按目录中的平台标记统计。八个桌面扩展现均有对应 2.0 接口的两平台短课。Windows 剩余四个公开包的导入问题列在下方。 [2.0 包与原版程序](../lib/bindings/desktop-extlibs.md)

完整课程目录包含 1,805 节。Windows 有 4 节仅适用于另一平台，Linux 有 461 节。两平台各有 30 节需要本机服务、6 节通过预编译包的独立构建入口运行、3 节需要独立 C 宿主。图形后端课程 Windows 有 155 节，Linux 有 140 节。安装两平台发行树时都保留完整学习目录，验收器根据平台和运行条件选择课程。

Shellwords 课逐项读取原生返回的参数数组。动态数组的整体相等比较仍有独立的已知问题。 [Shellwords 包验收记录](../dev/release-materials/provenance/shellwords-extension-runtime-20261202.json)

INI 课程在 `main` 内持有配置对象。两平台的 xlang 0.6.2 都复现了顶层配置对象的独立程序在输出后报 `RuntimeError`。 [INI 课程验收记录](../dev/release-materials/provenance/example-curriculum-batch-79-20261202.json)

XML SAX 的带前缀样本开启命名空间处理后可读出 URI，名字字段为空。课程另用关闭命名空间处理的读取器取得原始带前缀名称，并用 `parse` 报告格式错误的行号。 [XML SAX 与 Sitemap 验收记录](../dev/release-materials/provenance/example-curriculum-batch-82-20261203.json)

iCalendar 可以读取缺少开始时间的事件。重新生成前须补齐该字段。读回的对象提供事件与待办的常用属性，需要保留提醒和时区定义时也应保留原文。 [iCalendar 课程验收记录](../dev/release-materials/provenance/example-curriculum-batch-83-20261203.json)

Windows 压缩与归档课使用本地发布包。Linux 当前发布目录缺少这些包。 [压缩与归档验收记录](../dev/release-materials/provenance/example-curriculum-batch-84-20261203.json)

XML DOM 的带前缀样本可以读出名称各部分。格式错误样本抛出 `ValueError`，使用包的诊断接口取得行列。课程用 `auto` 接收节点对象。 [RSS 与 XML DOM 验收记录](../dev/release-materials/provenance/example-curriculum-batch-85-20261203.json)

XGE 图像路线有八节无需窗口，三节绘制课需要桌面图形后端。Linux 验收使用 Xvfb 和 Mesa 软件渲染。 [XGE 图像与纹理验收记录](../dev/release-materials/provenance/example-curriculum-batch-86-20261203.json)

XUI 导航和可访问节点短课在无窗口上下文中运行。原版窗口脚本的验收覆盖第一帧的布局与绘制，动作和通知由短课调用 XUI 接口验证。 [XUI 导航验收记录](../dev/release-materials/provenance/example-curriculum-batch-87-20261203.json)

运行基础课在 Windows x64 和 WSL Ubuntu x64 实测。内存快照反映进程级统计，调试开关由宿主决定。对象池课程验证已取出的引用可在清空后继续使用，以及最后引用释放时的析构。 [运行基础验收记录](../dev/release-materials/provenance/example-curriculum-batch-89-20261203.json)

编译包课用当前发布的 `xl build` 生成宿主。验收另检查移除构建用源码包后的部署结果，并记录 `xl run` 拒绝提供者模式的诊断。外部脚本课把一个 `.xl` 文件放在可执行文件旁。 [编译包验收记录](../dev/release-materials/provenance/example-curriculum-batch-90-20261203.json)

流程图课程用固定坐标核对视口换算和选中数量，在无窗口上下文中运行。原版的两个画布窗口在两端验证首帧布局和绘制，Linux 使用 Xvfb 和 Mesa 软件渲染。 [XUI 流程图与工作流验收记录](../dev/release-materials/provenance/example-curriculum-batch-91-20261203.json)

项目模板课程在终端运行。原版验收使用 IDE 工作进程的 JSON 请求和结果格式，覆盖必填字段错误、可选 README，以及生成的源码在两端检查和执行。 [项目模板验收记录](../dev/release-materials/provenance/example-curriculum-batch-92-20261203.json)

两端的 JSON Patch 课程均使用 1.0.0（ABI 1）。失败校验课检查后续操作失败时输入文档的值，合并课分别核对 `null` 删除和数组替换。 [JSON Patch 验收记录](../dev/release-materials/provenance/example-curriculum-batch-93-20261203.json)

CSV 与 TOML 的二十五节课程通过 Windows 发布版的检查、JIT 和独立程序验收。在 WSL 中使用 Linux 发布二进制及 Windows 发行的 CSV、TOML 和私有解析器源码包，二十五节也都通过。当前 Linux 发布目录没有这两个包，课程在目录中仍标为 Windows。TOML 诊断课里的缺值样本返回行号，列号为 0。写出课使用解析得到的文档，当前包写出 XLang 字面量字典时报告 `TypeError`。同一轮盘点发现 Linux 已新增 CBOR 包及原版脚本。 [CSV、TOML 与发布覆盖验收记录](../dev/release-materials/provenance/example-curriculum-batch-94-20261203.json)

CBOR 课程使用两端实际发行的 1.0.0（ABI 1）包。区分错误类别的例程用 `catch 类型 变量` 匹配异常。CSV 与 TOML 的六节错误处理课也改用分类捕获，并复核了各自的错误类型。当前 Linux 发行目录另新增 MessagePack 包及原版脚本。 [CBOR 与分类捕获验收记录](../dev/release-materials/provenance/example-curriculum-batch-95-20261203.json)

MessagePack 课程使用两端发行的 1.0.0（ABI 1）包。外部时间戳若含亚毫秒分量，当前包报告 `ValueError`。分段读取课用一个长度字节显式划分记录，解码器每次只接收一条完整记录。同期更新的 CBOR 包也在两端重验了十四节课程及其练习。 [MessagePack 与 CBOR 验收记录](../dev/release-materials/provenance/example-curriculum-batch-96-20261203.json)

错误类别验收发现，无效 XGE 粒子定义报告 `IOError`，MIME 原文超过字节限额报告 `RangeError`。修订后的短课显式捕获这些类别，并验证原有输出。该批盘点记录了 Linux 发行目录新增的 BSON 包与原版脚本。 [错误处理与发行覆盖验收记录](../dev/release-materials/provenance/example-curriculum-batch-97-20261203.json)

BSON 短课使用各平台实际安装的 3.0.0（ABI 1）包。文件课验收包括成功保存和替换，以及从缺失文件错误中恢复。Windows 的共享拒绝发布叠加内存分配故障仍可能留下临时文件。同期更新的 JSON Patch 包也在两端重验了十四节课。 [BSON 与 JSON Patch 验收记录](../dev/release-materials/provenance/example-curriculum-batch-98-20261203.json) · [Windows 原子保存限制](../dev/extlib_blockers/bson_atomic_save_cleanup.md)

ANSI 课程以纯文本和布尔值核对列宽及控制序列，可直接读取日志中的预期输出。Chardet 只在当前 Windows 发行目录提供，课程用 `Buffer` 校验包含零字节的输入，文件课验证 BOM 识别和正文解码。vCard 原版验收还核对了保存结果的 CRLF。 [文本处理验收记录](../dev/release-materials/provenance/example-curriculum-batch-99-20261203.json)

Aho-Corasick 和 Bloom 新课在 `main` 内持有自动机、扫描器和过滤器。Windows 的 Aho-Corasick 基础原版可用 JIT 运行，其独立程序在输出完成后报 `RuntimeError`。Linux 发行目录尚无两包。在隔离 WSL 中复制 Windows 发行的源码包后，十二节 Bloom 课程通过验收，Aho-Corasick 则在编译 `xac_create` 声明时报告类型不匹配。 [算法课程验收记录](../dev/release-materials/provenance/example-curriculum-batch-100-20261203.json)

CLI 原版在 JIT 和独立程序中读到各自宿主的参数，脚本传参课在两个执行模式下读到同样的选项和含空格路径。串口短课使用内存回环。Linux 设备原版在伪终端上另行验证了 `PING` 和 `PONG`。该批盘点记录了 Linux 新增的 HCL 包和原版脚本。 [CLI 与串口验收记录](../dev/release-materials/provenance/example-curriculum-batch-101-20261203.json)

HCL 课使用两端实际安装的 1.0.0（ABI 1）包。标量读取和语法校验通过固定输入核对，复合表达式作为文本保留，留给使用该配置的应用求值。更新后的 Windows dotenv 包也重验了两节现有课程。 [HCL 验收记录](../dev/release-materials/provenance/example-curriculum-batch-102-20261203.json)

MongoDB、MySQL 和 PostgreSQL 各新增四节短课，分别练习关闭连接后读取结果、区分空值与空内容，以及查询出错后的后续操作。Windows 和 WSL Linux 的客户端都连接到 WSL 内仅监听回环地址的临时实例。PostgreSQL 使用临时证书和 `sslmode=verify-full`。 [数据库课程验收记录](../dev/release-materials/provenance/example-curriculum-batch-103-20261203.json)

XUI 时间线的九节无窗口课使用固定帧、图层和坐标验证状态变化。图形课在两个区间内分别取一个像素，练习交换自绘和默认绘制的颜色。Linux 图形验收使用 Xvfb 和 Mesa 软件渲染。 [时间线课程验收记录](../dev/release-materials/provenance/example-curriculum-batch-104-20261203.json)

RabbitMQ 新增八节练习，覆盖二进制正文、长度为零的交付、队列归属、连接清理和交付标签。Windows 和 WSL Linux 的客户端使用 WSL 内同一个临时 RabbitMQ 4.0.5 实例。两端重验了两节入门课和包内二进制消息原版，Windows 还验证了专题目录中的原版。 [RabbitMQ 验收记录](../dev/release-materials/provenance/example-curriculum-batch-105-20261203.json)

Color 路线从十六进制格式和命名色推进到 HSV/HSL、半透明合成及两种背景状态下的文字对比度。阈值课让两组读数都显示为 4.5，再用原始数值判断。Linux 发行目录当前缺少 Color 包，兼容性验收在 WSL 临时快照中使用 Windows 发行的同一源码包。 [Color 验收记录](../dev/release-materials/provenance/example-curriculum-batch-106-20261203.json)

XGE 音频新增九节课。前三节无需窗口和音频设备，后六节用静音样本验证播放状态和资源生命周期。两端的三份原版播放范例在临时运行时中使用静音 WAV 验收，Linux 使用 Xvfb、Mesa 软件渲染和 ALSA 空输出配置。原版脚本从运行时目录解析 `data/tone.wav`，发行样本位于 `examples/xge/data/tone.wav`。 [XGE 音频验收记录](../dev/release-materials/provenance/example-curriculum-batch-107-20261203.json)

XGE 数据对象与剪贴板新增十节课。两端的七节无窗口课涵盖多种格式、零字节、按需提供器和共享句柄。三节桌面课在 Linux 私有 X11 显示中写入并读回固定内容，原版也在该显示中验证了两个进程之间的传输。Windows 验收环境无法创建独立窗口站，桌面样例在 Windows 完成了检查与构建。 [XGE 剪贴板验收记录](../dev/release-materials/provenance/example-curriculum-batch-108-20261203.json)

XGE 二维新增十五节短课。从坐标、帧间隔和平台能力起步，再按像素读回练习裁剪、混合和图元。Linux 绘制验收使用 Xvfb 和 Mesa 软件渲染。Windows 原版三十章均用一帧模式检查、构建和运行。逐章对照注明哪些主题由静态图解释，并为共用模块登记入口。 [XGE 二维课程](../examples/learn/extlibs/xge/drawing/README.md) · [Windows 原版对照](../examples/learn/extlibs/xge/drawing/legacy-windows.md) · [验收记录](../dev/release-materials/provenance/example-curriculum-batch-109-20261203.json)

XUI 页面布局与滚动新增十二节课。从标签、局部坐标、面板客户区推进到分栏、滚动条和行定位。浮层窗口与画布读回课使用单帧桌面宿主，Linux 图形验收使用 Xvfb 和 Mesa 软件渲染。两端各登记十一份原版脚本和一个共用模块，Windows 另核对十一份图册副本的源码。 [课程入口](../examples/learn/extlibs/xui/layout-scroll/README.md) · [验收记录](../dev/release-materials/provenance/example-curriculum-batch-110-20261203.json)

最终盘点时，Linux 发行目录增加了两份数据库专题的 Redis 原版。离线脚本验证协议字节和边界条件，联机脚本与已登记的顶层副本内容相同。 [Linux 扩展原版对照](../examples/learn/extlibs/legacy-linux.md)

XUI 菜单、工具栏与命令新增十四节课。从菜单编号、状态位和子菜单开始，再练习把工具栏隐藏的命令转入菜单，随后更新状态栏、定位弹层和访问派发事件。两端各补八份原版脚本的课程入口，Windows 另核对五份图册副本。 [课程入口](../examples/learn/extlibs/xui/command-controls/README.md) · [验收记录](../dev/release-materials/provenance/example-curriculum-batch-111-20261203.json)

`stb_image_resize2` 0.1.0（ABI 1）补齐 Linux 课程入口。原有两课改为跨平台，新增十二课讲解像素布局、色彩、alpha、缓冲区所有权和边界校验。两端均验证了十四节课、对应练习以及随包的 xlang 和 C 行填充程序。PNG 解码组合范例在 Windows 验证，Linux 当前发行目录提供缓冲区缩放。 [课程入口](../examples/learn/extlibs/stb-image-resize2/README.md) · [验收记录](../dev/release-materials/provenance/example-curriculum-batch-112-20261203.json)

Jieba 2.0 的十课从真实词典切分、UTF-8 偏移和 HMM，推进到复用分词器、处理零字节和匹配标题。libusb 2.0 的八课从枚举宿主设备推进到描述符筛选、关闭后的快照、错误诊断和按总线汇总。课程替换四节使用旧接口的短课，并更新两端原版对照。USB 验收覆盖 Windows 的非空清单和当前 WSL 的空清单。接口声明与物理设备传输需要另备设备和权限，本批运行覆盖枚举与参数校验。 [分词课程](../examples/learn/extlibs/jieba/README.md) · [USB 课程](../examples/learn/extlibs/libusb/README.md) · [验收记录](../dev/release-materials/provenance/example-curriculum-batch-113-20261203.json)

FreeType 2.0 的十课使用随包的固定字体，从打开字体面、检查码点和栅格化开始，再练习基线、前进量、字形缓冲所有权与边界校验。PDF 2.0 的十课从写出单页并重新打开开始，再读取标题和媒体框、换算单位、诊断输入错误并汇总页面方向。两端均验证了短课、对应练习和随包原版。Windows 还复验了两个中央原版并更新对照链接。 [字体课程](../examples/learn/extlibs/freetype/README.md) · [PDF 课程](../examples/learn/extlibs/pdf/README.md) · [验收记录](../dev/release-materials/provenance/example-curriculum-batch-114-20261203.json)

GLAD 2.0 的十课从创建 OpenGL 上下文开始，再练习实际清屏、像素读回、多窗口缓冲、交换和生命周期。Windows 使用本机图形驱动验收，Linux 使用 Xvfb 和 Mesa。ImGui 2.0 的十二课从生成文字与空帧开始，再用固定鼠标输入驱动按钮、保存应用状态、管理帧和借用绘制数据。ImGui 在 Linux 移除显示环境变量后运行。两端复验随包原版，Windows 另复验两份中央原版。 [OpenGL 课程](../examples/learn/extlibs/glad/README.md) · [ImGui 课程](../examples/learn/extlibs/imgui/README.md) · [验收记录](../dev/release-materials/provenance/example-curriculum-batch-115-20261203.json)

Sciter 2.0 的十课从打开窗口和计算整数开始，再用标准引擎检查及修改 DOM、运行 classic TIScript、诊断引擎模式和管理窗口。WebView 2.0 的十课从本地页面报告就绪开始，再练习 JSON 位置参数、Promise 正常与失败回复、注入脚本和回填页面。Windows 使用 WebView2，Linux 使用 Xvfb 和 WebKitGTK。两端复验随包原版。Windows 另复验两份中央原版并迁移对应入口。 [Sciter 课程](../examples/learn/extlibs/sciter/README.md) · [WebView 课程](../examples/learn/extlibs/webview/README.md) · [验收记录](../dev/release-materials/provenance/example-curriculum-batch-116-20261203.json)

XUI 本地化、主题和样式新增十四课。先用译文编号切换语言，再练回退、刷新标签、枚举条目与观察修订。样式课从默认主题和属性描述符开始，再验证类型规则、命名样式继承、类、内联及禁用状态。在两个发行目录各补五份原版对照。短课在无桌面环境验证，四份窗口原版用实际一帧复核。 [课程入口](../examples/learn/extlibs/xui/localization-styles/README.md) · [验收记录](../dev/release-materials/provenance/example-curriculum-batch-117-20261203.json)

XUI 文本编辑、查找与替换新增十六课。从多行文本、UTF-8 选区和撤销开始，再讲匹配快照、捕获组、批量替换与跨文档搜索。两平台各补六份原版对照，Windows 另有两份图册入口。`textedit.xl` 使用有限帧模式验证窗口，其余原版和短课在无窗口环境验证。 [课程入口](../examples/learn/extlibs/xui/edit-search/README.md) · [验收记录](../dev/release-materials/provenance/example-curriculum-batch-118-20261203.json)

XUI 单行输入、装饰与标签新增十五课。顺序从提示、装饰状态和清空按钮展开，接着在图形后端核对纹理引用与自绘结果，再练习焦点、快捷键、复用命令和提交标签。两平台各补五份原版对照，Windows 另补两份图册入口。 [课程入口](../examples/learn/extlibs/xui/line-input/README.md) · [验收记录](../dev/release-materials/provenance/example-curriculum-batch-119-20261203.json)

XUI 工具提示与本地链接新增十二课。从静态提示和链接回调展开，再用固定更新步长观察悬停延迟、显示和关闭。离屏课程还练习自定义锚点、动态回复和采样自绘色块。两平台各补四份原版对照，Windows 另补一个图册入口。 [课程入口](../examples/learn/extlibs/xui/tooltips/README.md) · [验收记录](../dev/release-materials/provenance/example-curriculum-batch-120-20261203.json)

XUI 停靠面板与布局恢复新增十五课。从登记窗口、分组和选择标签展开，再查询窗格几何、放置位置和滚动按钮，最后观察浮动、隐藏、状态回调、布局恢复及窗口业务数据。两平台各补三份原版对照，Windows 另补一个图册入口。 [课程入口](../examples/learn/extlibs/xui/dock-layout/README.md) · [验收记录](../dev/release-materials/provenance/example-curriculum-batch-121-20261203.json)

XUI 编辑辅助与输入处理新增十五课。先配置代码控件并对独立文档执行命令，再观察输入预览、提交和标记渲染，最后核对补全请求的文档版本并操作签名帮助。两平台各补五份原版对照，Windows 另补一个图册入口。 [课程入口](../examples/learn/extlibs/xui/code-assistance/README.md) · [验收记录](../dev/release-materials/provenance/example-curriculum-batch-122-20261203.json)

XUI 颜色、日期与文件选择新增十六课。从颜色值和日期格式展开，再观察色格点击、范围端点和日历弹层，最后练习文件筛选、上级目录、确认和取消。两平台各补三份原版对照，Windows 另补三份图册入口。 [课程入口](../examples/learn/extlibs/xui/pickers-and-dialogs/README.md) · [验收记录](../dev/release-materials/provenance/example-curriculum-batch-123-20261203.json)

XUI 图标与资源新增十五课。从图集区域、矢量名称和分类登记开始，再比较内存和文件来源，接着练习选择器回调、自绘像素和库存槽共享。两个发行目录各补七份原版对照，其中五份窗口原版用有限帧验收。 [课程入口](../examples/learn/extlibs/xui/icon-assets/README.md) · [验收记录](../dev/release-materials/provenance/example-curriculum-batch-124-20261204.json)

Diff 1.0.0 的两节文本比较课程扩展至 Linux，并补充原版 `data_format/diff.xl` 的教学入口。 [课程入口](../examples/learn/extlibs/README.md#文本比较与排版) · [Linux 原版对照](../examples/learn/extlibs/legacy-linux.md)

XUI 消息列表、消息框与通知新增十八课。先练消息节点、选择事件和背景自绘，再区分确认与取消，最后用固定更新步长核对短提示到期、Toast 关闭原因和队列补位。两端各补六份原版对照，Windows 另补四份图册入口。 [课程入口](../examples/learn/extlibs/xui/messages-and-notifications/README.md) · [验收记录](../dev/release-materials/provenance/example-curriculum-batch-125-20261204.json)

XUI 几何、自定义绘制与表面新增十八课。先练习路径、命中测试和图表坐标，再核对共享表面、局部像素更新、裁剪及会话结束状态，最后练习控件自绘、缓存刷新和后端回调。两端各补九份原版对照，Windows 另补图册和无窗口目录各一份。 [课程入口](../examples/learn/extlibs/xui/painting-and-surfaces/README.md) · [验收记录](../dev/release-materials/provenance/example-curriculum-batch-126-20261204.json)

XUI 上下文、控件树与资源归属新增十九课。先建立和移动控件，再比较管理器、类型和实例数据的存取，最后观察单元格弱引用、按需提供二进制数据和错误回调。两端各补六份原版对照，Windows 另补三个图册入口和一个内容独立的无窗口版本。 [课程入口](../examples/learn/extlibs/xui/context-and-ownership/README.md) · [验收记录](../dev/release-materials/provenance/example-curriculum-batch-127-20261204.json)

XUI 文字塑形、换行与富文本新增十七课。先核对塑形簇和光标的 UTF-8 位置，再观察换行、行距、高度限制和离屏绘制，最后练习跨样式选区、片段导出和文档视图重绘。课程使用随附的测试字体。两端各补三份原版对照，Windows 另补一份图册入口。 [课程入口](../examples/learn/extlibs/xui/text-shaping-and-layout/README.md) · [验收记录](../dev/release-materials/provenance/example-curriculum-batch-128-20261204.json)

XUI 图表、批量条目和二维码新增十八课。先比较图表系列、列长度、范围和命中事件，再配置面包屑、菜单栏和状态栏，最后核对二维码的内容、版本、容量及离屏像素。两端各补三份原版对照，Windows 另补两份图册入口。 [课程入口](../examples/learn/extlibs/xui/charts-control-items-and-qr/README.md) · [验收记录](../dev/release-materials/provenance/example-curriculum-batch-129-20261204.json)

XUI 虚拟摇杆与外部拖放新增十六课。摇杆从轴值与死区练到方向通道、指针捕获和释放，拖放从启用接收区练到动作协商、提交与二进制载荷。两个指针课使用 XGE 离屏帧，其余十四课可无窗口运行。两端各补两份原版对照，Windows 另补一份图册入口。 [课程入口](../examples/learn/extlibs/xui/joystick-and-drag/README.md) · [验收记录](../dev/release-materials/provenance/example-curriculum-batch-130-20261204.json)

XUI 控件图册与嵌入式浏览器新增十四课。从常驻选择器练到页面清理、固定步进和页内回调，再检查 WebView 的创建、就绪条件和关闭通知。默认发行包走本地 HTML 课的终端回退。两端各补两份中央原版对照，Windows 另补四份图册入口。 [课程入口](../examples/learn/extlibs/xui/gallery-and-browser/README.md) · [验收记录](../dev/release-materials/provenance/example-curriculum-batch-131-20261204.json)

XGE 路径、渐变与图层合成新增十六课。从类型化轮廓、填充规则、裁剪区间和色标，推进到场景效果、绘制顺序和 Alpha 遮罩。后半段通过小型离屏目标读回像素。两端各补一份圆形遮罩原版对照，Windows 另补七份形状陈列。 [课程入口](../examples/learn/extlibs/xge/shape-compositing/README.md) · [验收记录](../dev/release-materials/provenance/example-curriculum-batch-132-20261204.json)

XGE 输入法事件与文本客户端新增十四课。八节跨平台课使用固定的组合事件练习 UTF-8 选区、提交替换和顺序重读。五节 Windows 课在本程序自己的窗口刷新 TSF 文本快照和检查候选状态。Linux 专用课验证原生接口的实际不可用状态，并继续读取应用事件。两端补上输入法文本客户端原版对照。 [课程入口](../examples/learn/extlibs/xge/ime-text-input/README.md) · [验收记录](../dev/release-materials/provenance/example-curriculum-batch-133-20261204.json)

XGE 游戏循环、碰撞与网格新增二十二课。先拆开输入、模拟步和绘制，再练习矩形与圆形重叠、反弹、网格连通区、占用与空格选择。两平台的九个随包游戏沿用原版的帧数参数验收，Windows 的另一份源码和素材经散列校验后共用同一课程对照。 [课程入口](../examples/learn/extlibs/xge/game-mechanics/README.md) · [原版对照](../examples/learn/extlibs/xge/game-mechanics/legacy-topics.md) · [验收记录](../dev/release-materials/provenance/example-curriculum-batch-134-20261204.json)

Windows OP 新增十四课。窗口课覆盖坐标、绑定和消息，图像课在程序自己创建的窗口验证颜色、裁剪与模板，内存课只用本进程内的固定 C 样本。`op_memory.xl` 和两份随包 C 源码分别通过验收。`op_interactive.xl` 的验收范围是语法检查和默认启动守卫。两份原版都已纳入课程对照。 [课程入口](../examples/learn/extlibs/op/README.md) · [原版对照](../examples/learn/extlibs/legacy-topics.md) · [验收记录](../dev/release-materials/provenance/example-curriculum-batch-135-20261204.json)

收口验收从课程首页递归检查了 125 份导航文档，三条路线的 1,805 节课程都可到达。便携 ZIP 随运行包提供 `examples/learn/` 和原版目录，在线差分遵循当前更新器的受管文件范围。归档测试在隔离的本地候选上进行。解包后用包内编译器复核三个方向的代表课程、独立 C 宿主、预编译包与图形入口。 [课程入口](../examples/learn/README.md) · [更新范围](../ide/tools/update/README.md#初始化与差分) · [收口验收](../dev/release-materials/provenance/example-curriculum-batch-136-20261204.json)

Windows 的 13 份原版入门教程、38 份[语言速查范例](../examples/learn/language/quick-reference-topics.md)、69 份[标准库专题](../examples/learn/stdlib/legacy-topics.md)、225 份[扩展专题](../examples/learn/extlibs/legacy-topics.md)、9 份[综合应用](../examples/learn/stdlib/legacy-apps.md)和 6 份 HTTP 应用脚本已有课程链接。旧 HTTP 应用仍保留已记录的编译失败。Windows 有 66 份、Linux 有 59 份 [XGE 原版范例对照](../examples/learn/extlibs/xge/legacy-topics.md)，涵盖形状合成、图像、渲染、输入、粒子、音频、剪贴板和字体。两平台各有 28 份 [XGE3D 原版范例对照](../examples/learn/extlibs/xge3d/legacy-topics.md)。两平台各有 203 份 [XUI 原版范例对照](../examples/learn/extlibs/xui/legacy-topics.md)，涵盖控件、页面布局、滚动、菜单命令、本地化与样式、文本编辑与查找、编辑辅助、单行输入与标签、图标与资源、颜色与日期选择、文件对话框、消息列表与通知、停靠布局、工具提示与链接、文档模型、图片资源、终端、时间线、几何和自定义绘制、控件树与资源归属、文字塑形与富文本、图表、批量条目、二维码、虚拟摇杆、外部拖放、控件图册和嵌入式浏览器。Windows 另有 70 份[图册对照](../examples/learn/extlibs/xui/control-states/legacy-windows-gallery.md)和 3 份[无窗口范例对照](../examples/learn/extlibs/xui/document-view/legacy-windows-headless.md)。Linux 的 30 份原版扩展脚本已有[原版扩展范例对照](../examples/learn/extlibs/legacy-linux.md)，原版 Redis 数据操作仍需专用本机服务。两端其余旧脚本按原目录列出，例如回归套件和图形范例。

Windows 当前还有四个公开扩展包无法导入。使用单独的 import 和一行输出复核，`xl check` 与 `xl run` 均失败。三个网络包的接口诊断与现行课程见 [HTTP 扩展的发行包导入状态](../examples/learn/extlibs/xhttp/README.md#发行包导入状态)。

| 扩展包 | 当前发行目录中的阻断 |
| --- | --- |
| `xge_shape_ex` | 2.0.0 要求 `_xge_native` 2.0.0 ABI 1，已安装的是 3.0.0 ABI 2。当前 `xge` 有已验收的形状和 SVG 短课。 |
| `xhttp.body_file` | `AsyncFile.detach` 调用无法解析。 |
| `xhttp.client` | 传输构造、`NetEngine.nativeHandle` 和 `TlsConfig` 与当前类型接口不匹配。 |
| `xws` | `WsUpgrade.protocol`、`WsUpgrade.extensions` 和传输的原生句柄无法匹配。 |

## 参考

课程借鉴按概念递进的小例、带注释的完整程序，以及学完立即动手的教学安排。xlang 源码与输出按本仓库的编译器和 API 编写。 [Rust by Example](https://doc.rust-lang.org/rust-by-example/) · [Go by Example](https://gobyexample.com/) · [Real Python 入门路径](https://realpython.com/learning-paths/python-basics/)
