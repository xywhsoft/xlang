# XGE 输入法事件与文本客户端

从组合开始、更新和结束三个事件入手，学习如何读出 UTF-8 字节选区、应用提交文本，以及在缓冲区太小的时候保留事件次序。Windows 课程继续使用程序自己的窗口，核对候选窗口锚点、注册文本提供者并刷新编辑器快照。Linux 课检查原生接口的实际能力，同时处理应用提交的输入事件。

## 运行条件

需要 xlang 0.6.2、XGE 3.0.0（ABI 2）和发行包自带的依赖。第 01 至 08 课和 Linux 专用课以手动模式运行。第 09 至 13 课需要 Windows x64 和可用的 Windows Text Services Framework（TSF）桌面会话。程序运行一帧后退出。请保留同目录的 `ime_queue.xl` 和 `tsf_frame.xl`。

从对应发行根目录运行第一课。预期依次输出 `true`、`茶`、`true true`。每课源码头部另有一项修改练习。

```powershell
./xl.exe run examples/learn/extlibs/xge/ime-text-input/01_read_composition_start_update_and_end_in_order.xl
```

```sh
./xl run examples/learn/extlibs/xge/ime-text-input/01_read_composition_start_update_and_end_in_order.xl
```

## 组合、提交与字节区间

| 课程 | 观察点 |
| --- | --- |
| [按顺序读取组合开始、更新和结束](01_read_composition_start_update_and_end_in_order.xl) | 检查事件类型、组合正文和序号。 |
| [读取 UTF-8 字节选区和组合显示属性](02_read_utf8_selection_offsets_and_display_attributes.xl) | 用三字节和四字节字符核对光标与选区。 |
| [用提交文本替换文档中的字节区间](03_apply_a_commit_to_a_document_byte_range.xl) | 按半开区间替换正文并保留后缀。 |
| [把临时组合与已提交正文分开保存](04_keep_preview_separate_from_the_committed_document.xl) | 分别处理更新、提交和结束。 |
| [扩大缓冲区后保留组合事件的队列次序](05_retry_the_same_composition_before_the_next_key_event.xl) | 缓冲区不足时读到所需大小，随后验证同一条事件和下一条按键的次序。 |
| [从通用队列识别应用提交的合成事件](06_route_synthetic_composition_through_the_general_queue.xl) | 核对通用队列、原生兼容队列和来源标记。 |
| [按字节提交一个完整的 UTF-8 前缀](07_post_a_complete_utf8_prefix_with_an_explicit_byte_count.xl) | 用完整字符边界指定计数字节范围。 |
| [分别读取普通字符码点和输入法提交文本](08_distinguish_a_typed_codepoint_from_a_composition_commit.xl) | 比较两个事件的码点字段与 UTF-8 载荷字段。 |

第 02、03 课用 `xge.readUtf8` 将事件的字节偏移转换为 `string.slice` 所用的码点索引。输入落在多字节字符内部时，辅助函数会拒绝该边界。

## Windows 文本客户端与候选窗口

| 课程 | 观察点 |
| --- | --- |
| [光标移动后更新候选窗口锚点](09_update_a_candidate_anchor_when_the_caret_moves.xl) | 对程序自己的窗口设置帧缓冲区坐标，再读回锚点。 |
| [向原生文本客户端提供选区并刷新](10_provide_a_selection_to_a_native_text_client.xl) | 注册选区快照，再主动刷新并核对回调次数。 |
| [为较长文档提交带版本的文本窗口](11_provide_a_document_window_with_a_revision.xl) | 分别表达窗口内选区、全文偏移、全文字节数和版本。 |
| [切换两个原生文本提供者并解除注册](12_switch_between_two_native_text_providers.xl) | 比较焦点切换时两个提供者的内容，解除注册后查询刷新状态。 |
| [显示自绘候选列表前检查候选状态](13_inspect_candidates_before_showing_a_custom_list.xl) | 切换输入法模式并读取候选列表的可见和可选择状态。 |

## Linux 原生能力探测

[在 Linux 查询原生文本客户端能力并继续处理应用输入](14_handle_an_unavailable_native_text_client_on_linux.xl)对当前发行包执行注册和刷新，观察接口返回的 `XGE_ERROR_UNSUPPORTED`，再读回一条应用提交的文本。

组合与提交课程参考 W3C 输入事件草案的阶段划分。Windows 章节结合 TSF 的文本存储与选区布局文档，用 XGE 自己的 UTF-8 字节偏移表达选区。候选列表课核对打开候选列表之前的状态，候选项内容由桌面输入法在实际组合时填入。 [W3C 输入事件草案](https://www.w3.org/TR/input-events-2/#input-event-order-during-composition) · [Microsoft TSF 文本存储](https://learn.microsoft.com/en-us/windows/win32/tsf/text-stores) · [TSF 文本布局坐标](https://learn.microsoft.com/en-us/windows/win32/api/textstor/nf-textstor-itextstoreacp-gettextext)

发行原版 `ime_text_client.xl` 在 Windows 注册一份带选区的文本快照，在 Linux 输出 Windows TSF 的运行条件。 [原版范例对照](../legacy-topics.md#输入法文本客户端)
