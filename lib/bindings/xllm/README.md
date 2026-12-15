# xllm

从六段离线程序开始练习 `import "xllm" as model`。使用 XRT 的 xllm 3.2.0，无需账号或网络。从安装目录执行命令，Linux 下将 `.\xl.exe` 换成 `./xl`。

1. 运行 `.\xl.exe run extlibs/xllm/examples/estimate_text.xl`，输出 2 和 4。把 `hello` 缩短为四个字母，观察第一个结果变为 1。上游把所有 ASCII 字符合计后除以四并向上取整，再加上非 ASCII 字符数。这是近似估算，服务端使用的分词器可能给出不同结果。
2. 运行 `.\xl.exe run extlibs/xllm/examples/diagnostic_names.xl`，输出 `xllm.parser parse parse`。依次读出错误来源、发生阶段和原因。试着把错误码换成 `XLLM_ERROR_TIMEOUT`，观察第三项的变化。
3. 运行 `.\xl.exe run extlibs/xllm/examples/message_budget.xl`，先看到空消息的 12，再看到写入 `hello` 后的 14。改成 `hello中文`，对比第一课，看看正文以外的固定开销。
4. 运行 `.\xl.exe run extlibs/xllm/examples/text_part.xl`，输出 `first second`。同一片段写了两次，消息各保留一份。试着删除第二次 `addPart`，观察索引 1 越界时的错误。
5. 运行 `.\xl.exe run extlibs/xllm/examples/file_part.xl`，依次输出 `1 3` 和 `0 3`。第一列是片段数，第二列是先前读出的字节数。改用纯文本后，独立的字节副本仍然有效。
6. 运行 `.\xl.exe run extlibs/xllm/examples/tool_arguments.xl`，依次输出 `today {}` 和 `calendar {"day":1}`。给第一个调用也传入第三个参数，观察省略参数和传入字符串的差别。这里只构造消息，不会执行这些工具。

## 读写和释放

`Llm.estimateTextTokens` 以只读 C 字符串传参。空串返回 0，内嵌 NUL 会抛出 Error，防止 C 端只读入前缀。`errorCodeName`、`errorDomainName`、`errorStageName` 和 `finishReasonName` 将借用的名称复制成独立字符串，未知枚举返回 `unknown`。

用 `Part.open(kind)` 或 `Message.open(role)` 创建对象，在创建线程使用并调用 `close()`。释放后再次读写会报错。写入方法返回 `bool`，请检查结果。普通文本不能含 NUL，二进制内容使用 `bytes`。读出的字符串和字节均为独立副本，未设置的文本为 `null`。索引从 0 开始，先检查 `partCount` 或 `toolCallCount`。

- `Message.addPart` 深复制片段并清除纯文本，`setContent` 清空已加入的片段。两者保留独立的工具调用记录。传入空字符串与清除可选字段不同，可用 `clearReasoning()` 和 `clearToolCallId()` 恢复缺省值。
- `Part.setText` 将种类切换为 `XLLM_PART_TEXT`。`setImageUrl(url)` 清除二进制数据并保留原媒体类型，第二个参数可替换媒体类型。`setImageData`、`setAudioData` 和 `setFileData` 需要非空媒体类型。上游切换种类时可能保留其他字段，创建无关片段时请另开对象。
- `Part.setNative(type, json)` 与 `Message.setNative(json)` 会验证 JSON。空串返回 `false`，语法错误可能触发 XRT 解析异常，原值保留。`addToolCall` 则按原样存储参数文本，名称不能为空。

当前候选映射上游 71 个函数中的 22 个和 58 个常量。模型客户端、请求、响应、流事件和执行器仍需单独映射和验收。离线请求序列化只在原生对照中调用。
