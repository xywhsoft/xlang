# xllm

从两段离线程序开始练习 `import "xllm" as model`。使用 XRT 的 xllm 3.2.0，无需账号或网络。从安装目录执行命令，Linux 下将 `.\xl.exe` 换成 `./xl`。

1. 运行 `.\xl.exe run extlibs/xllm/examples/estimate_text.xl`，输出 2 和 4。把 `hello` 缩短为四个字母，观察第一个结果变为 1。上游把所有 ASCII 字符合计后除以四并向上取整，再加上非 ASCII 字符数。这是近似估算，服务端使用的分词器可能给出不同结果。
2. 运行 `.\xl.exe run extlibs/xllm/examples/diagnostic_names.xl`，输出 `xllm.parser parse parse`。依次读出错误来源、发生阶段和原因。试着把错误码换成 `XLLM_ERROR_TIMEOUT`，观察第三项的变化。

`Llm.estimateTextTokens` 以只读 C 字符串传参。空串返回 0，内嵌 NUL 会抛出 Error，防止 C 端只读入前缀。`errorCodeName`、`errorDomainName`、`errorStageName` 和 `finishReasonName` 将借用的名称复制成独立字符串，未知枚举返回 `unknown`。

当前候选公开这五个静态方法和 48 个常量。模型客户端、请求、响应、流事件和执行器仍需单独映射和验收。离线请求序列化只在原生对照中调用。
