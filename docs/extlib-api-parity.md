# 十五个扩展库的 API 补齐与验收

基线是两轮已交付包使用的 SDK。Windows 与 Linux 使用不同上游版本时，
分别记录平台可用的功能和证据。需要使用原有 C 接口无法覆盖的公开功能时，
优先复用上游的生成绑定、内联接口或原始实现，再考虑精确的 C ABI 适配。

每个包按上游声明或功能组列出映射，覆盖函数、参数、返回值、常量、记录字段、
回调以及资源的拥有和借用关系。逐项记录平台和验收状态。包的原生符号可见
和 xlang 可调用是两项证据。硬件、外部服务和 GUI 的验收需用相应的实际夹具。

| 包 | 对照基线 | 首批需要补齐的公开功能 |
| --- | --- | --- |
| `yaml` | libfyaml 0.9.6 的 `libfyaml.h` 与公开子头 | 事件、令牌、文档编辑、标签与别名、回调输入输出、路径查询和发射选项 |
| `leveldb` | LevelDB 1.23 `leveldb/c.h` 与公开 C++ 接口 | 属性、压实与修复、比较器、过滤器、缓存、环境和完整读写选项 |
| `rocksdb` | Windows 11.1.1、Linux 9.11.2 的公开头 | 列族、事务、合并运算符、检查点、备份、外部 SST、批写和选项 |
| `mongodb` | MongoDB C Driver 2.5.10 的 libmongoc、libbson | BSON 类型及构建、客户端池、扩展 CRUD、会话、事务、监视流和 GridFS |
| `mysql` | Windows MariaDB Connector/C 3.4.11、Linux 的已交付 libmariadb3 | 预处理语句、参数和结果类型、异步调用、事务、元数据和连接选项 |
| `postgresql` | libpq Windows 18.7、Linux 18.6 | 非阻塞连接与查询、参数化与预处理、流水线、COPY、通知和 Large Object |
| `rabbitmq` | rabbitmq-c Windows 0.18.1、Linux 0.15.0 | TLS、确认和退回、协议方法与属性、消费及重连时的状态处理 |
| `freetype` | Windows 2.15.0、Linux 2.14.2 的公开头 | 字体和字符映射、轮廓、字距、变体、颜色、缓存和流 |
| `glad` | GLAD 2.0.8 的 API 注册表和生成器，及已交付 GLFW | API 配置、生成后的入口与扩展、共享与外部加载上下文 |
| `imgui` | Dear ImGui 1.92.5 和同批 Dear Bindings 的公开接口 | 控件族、输入、字体、绘制命令和渲染后端接入 |
| `jieba` | CppJieba 5.6.7 的分词、词典和提取接口 | 词性、关键词、HMM 及限长分词、用户词典和模型配置 |
| `pdf` | PDFio 1.6.6 的 `pdfio.h` 和 `pdfio-content.h` | 对象模型、页面内容流、图形、字体、图像、加密、密码和权限 |
| `sciter` | ABI 9 经典 TIScript SDK、ABI 10 标准 JavaScript 6.0.5.7 | DOM、事件、脚本值、资源及宿主交互，按照各自 ABI 分别验收 |
| `webview` | webview 0.12.0 `webview.h` | 宿主嵌入、原生句柄、GUI 调度、绑定管理和版本信息 |
| `libusb` | Windows 1.0.30、Linux 1.0.29 的 `libusb.h` | 配置描述符、控制及中断传输、异步与取消、事件和热插拔 |

表内功能用于定位开发起点。最终验收使用各包逐项的上游声明映射。
独立 `webview` 由自己的包交付，`xui.WebView` 由 XUI 管理。

使用 [头文件目录工具](../tools/catalog_extlib_header.py) 提取锁定 SDK 的声明。
`--sdk-root` 指定 SDK 根目录，`--header` 指定要编译并检查的公开头，
`--public-root` 纳入公开头引用的下级目录。使用 `--target` 选择目标平台，
并用 `-I` 提供该平台的依赖头。输出包含头文件摘要、声明类型和指定前缀的宏，
供后续绑定逐项对照。函数数量用于描述审计范围，可用性由 xlang 测试确认。

## WebView 0.12.0 的运行时公开接口

| 上游入口 | xlang 调用 |
| --- | --- |
| `webview_create`、`webview_destroy` | `Window(debug, host)`、`Window.close()` |
| `webview_run`、`webview_terminate`、`webview_dispatch` | `Window.run()`、`Window.stop()`、`Window.dispatch(action)` |
| `webview_get_window`、`webview_get_native_handle` | `Window.nativeWindow()`、`Window.nativeHandle(kind)` |
| `webview_set_title`、`webview_set_size` | `Window.title(value)`、`Window.size(width, height, hint)` |
| `webview_navigate`、`webview_set_html` | `Window.navigate(url)`、`Window.html(content)` |
| `webview_init`、`webview_eval` | `Window.init(script)`、`Window.eval(script)` |
| `webview_bind`、`webview_unbind`、`webview_return` | `Window.bind(name, handler)`、`Window.unbind(name)`、`Window.replyStatus(id, status, json)` |
| `webview_version` | `webview.version()` |

版本记录包含三个数字分量和三个字符串字段。句柄种类、尺寸提示和状态
沿用 C API 常量。状态宏对应 `succeeded()` 和 `failed()`。
绑定和调度持有各自闭包，原生排队回调保存标识。窗口销毁时清理注册和
等待调度的闭包。解绑时正在执行的回调持有独立的调用期引用。

## YAML 文档树与事件流

| libfyaml 0.9.6 入口 | xlang 调用 |
| --- | --- |
| `fy_scan`、`fy_scan_token_free` | `Reader.nextToken()` 返回令牌快照 |
| `fy_parser_parse`、`fy_parser_event_free` | `Reader.nextEvent()` 返回事件快照 |
| `fy_emit_event_from_parser`、`fy_emit_to_string_collect` | `formatStream()` 格式化多文档流 |
| `fy_emit_event_create`、`fy_emit_event` | `Writer` 创建并发射流、文档及节点事件 |
| `fy_document_create`、`fy_document_set_root` | `Document()`、`replaceRoot()` |
| `fy_node_sequence_insert_before`、`fy_node_sequence_append`、`fy_node_sequence_remove` | `insert()`、`append()`、`removeAt()` |
| `fy_node_mapping_append`、`fy_node_pair_set_value`、`fy_node_mapping_remove_by_key` | `setEntry()`、`removeEntry()` |
| `fy_node_set_tag`、`fy_node_set_anchor_copy`、`fy_node_resolve_alias`、`fy_document_resolve` | `setTag()`、`setAnchor()`、`aliasPath()`、`resolve()` |

文档持有 libfyaml 借用的片段和标签文本。读取的事件和令牌为独立快照。
输入输出回调、事件的全部元数据、路径表达式和其余树操作仍需逐项补齐。

## Jieba 词典、模型与 TextRank

`DictionaryFiles` 支持单独指定资源路径，新增文件和内存两种运行期用户词典加载。
HMM 查询映射四个状态的起始、转移和发射对数权重。`TextRank` 提供独立实例及
窗口大小、迭代次数和返回数设置。词典底层查询结构及各独立分词器的公开细节继续对照。
