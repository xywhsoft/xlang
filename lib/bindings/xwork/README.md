# xwork

本批练习读取 xwork 3.11.0 的错误名称和运行配置。包的 ABI 版本为 10，使用同批 xllm、xllm-session、xhttp、xhttp-policy 和 xhttp-client。练习无需网络、模型账号或本地服务，也不会运行工具。

从安装目录执行命令，Linux 下把 `.\xl.exe` 换成 `./xl`。

1. 运行 `.\xl.exe run extlibs/xwork/examples/error_names.xl`，输出 `context timeout`。把第二个常量改成 `XWORK_ERROR_LIMIT`，观察名称变化。未知错误码返回 `unknown`。返回值是从库的只读文本复制出的独立字符串。
2. 运行 `.\xl.exe run extlibs/xwork/examples/runtime_limits.xl`，输出 `64 4096 256`，分别表示任务、事件和计划上限。试着读取 `iMaxEventTextBytes`，它以字节为单位。
3. 运行 `.\xl.exe run extlibs/xwork/examples/independent_limits.xl`，输出 `3 64`。每次调用 `Work.runtimeConfigInit()` 都会得到独立的配置值。保留初始化器设置的结构大小和 ABI 版本。

`RuntimeConfig` 直接对应上游结构的十个字段。创建运行时、持有快照以及释放对象的操作目前仅在原生对照中验证。其余接口还需要生命周期、错误和回调验收。
