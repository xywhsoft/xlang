# xllm-session

会话预算和状态名称的离线练习。包名中有连字符，用 `import "xllm-session" as session` 导入。上游版本为 3.0.0-dev，ABI 为 2，依赖同批的 xllm 3.2.0。运行时不需要模型、账号或网络。

从安装目录开始，Linux 下将 `.\xl.exe` 换成 `./xl`。

1. 运行 `.\xl.exe run extlibs/xllm-session/examples/safety_budget.xl`。三种窗口的安全余量分别为 8000、9000 和 32000。把中间的窗口改为 266700，观察何时超过下限。
2. 运行 `.\xl.exe run extlibs/xllm-session/examples/output_budget.xl`。单次最大输出将预留量限制在 8192。把该值改为 30000，窗口的六分之一会成为新的限制，输出 20000。
3. 运行 `.\xl.exe run extlibs/xllm-session/examples/state_names.xl`。得到 `user_appended` 和 `model_in_flight`。查询只把枚举值转为名称，未知值返回 `unknown`。

`Session.computeSafetyReserve` 的参数与结果均为 64 位无符号数。`Session.computeOutputReserve` 的窗口同为 64 位，输出上限和结果为 32 位无符号数。传入零上限会得到零。两个函数各自独立计算，调用者需另外检查剩余空间。状态名由上游借出，语言层复制成独立字符串。

本批只公开上述三个静态方法和 17 个常量。库中的会话对象、持久化、压缩、调用过程和回调尚未映射。C 对照测试会创建和销毁会话，验证失败、回滚和清空，这部分只计入原生验证。
