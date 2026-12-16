# xllm-session

会话预算和状态名称的离线练习。包名中有连字符，用 `import "xllm-session" as session` 导入。上游版本为 3.0.0-dev，ABI 为 2，依赖同批的 xllm 3.2.0。运行时不需要模型、账号或网络。

从安装目录开始，Linux 下将 `.\xl.exe` 换成 `./xl`。

1. 运行 `.\xl.exe run extlibs/xllm-session/examples/safety_budget.xl`。三种窗口的安全余量分别为 8000、9000 和 32000。把中间的窗口改为 266700，观察何时超过下限。
2. 运行 `.\xl.exe run extlibs/xllm-session/examples/output_budget.xl`。单次最大输出将预留量限制在 8192。把该值改为 30000，窗口的六分之一会成为新的限制，输出 20000。
3. 运行 `.\xl.exe run extlibs/xllm-session/examples/state_names.xl`。得到 `user_appended` 和 `model_in_flight`。查询只把枚举值转为名称，未知值返回 `unknown`。

`Session.computeSafetyReserve` 的参数与结果均为 64 位无符号数。`Session.computeOutputReserve` 的窗口同为 64 位，输出上限和结果为 32 位无符号数。传入零上限会得到零。两个函数各自独立计算，调用者需另外检查剩余空间。状态名由上游借出，语言层复制成独立字符串。

## 从配置到会话

4. 运行 `.\xl.exe run extlibs/xllm-session/examples/effective_budget.xl`，第一行是 `204800 131072`，第二行是 `32768 8000 164032`。试着把第二行的三个数相加。默认窗口从总量中扣除输出预留和安全余量，输出上限可以大于预留量。
5. 运行 `.\xl.exe run extlibs/xllm-session/examples/window_modes.xl`，输出 `100000`、`107000`。共用窗口下可输入量取输入上限和窗口剩余量的较小值。独立窗口只从输入上限扣除安全余量。把输出预留从 12000 改为 6000，观察哪一行会变化。
6. 运行 `.\xl.exe run extlibs/xllm-session/examples/first_turn.xl`，输出 `1 2 2`。轮次、条目数、最后的序号是不同概念。试着再增加一条同轮消息。
7. 运行 `.\xl.exe run extlibs/xllm-session/examples/abort_call.xl`，依次输出 `model_in_flight`、`user_appended 1`。对照第 3 课。在开始调用后中止，观察状态和还保留的记录。
8. 运行 `.\xl.exe run extlibs/xllm-session/examples/change_model.xl`，依次输出 `1 164032`、`1 904464`。在没有模型调用进行时换用内置配置，留意原有条目和输入预算分别怎样变化。
9. 运行 `.\xl.exe run extlibs/xllm-session/examples/profile_override.xl`，输出 `200000 general`。试着把输入上限改成 1000000，它比内置配置的限制多 1，创建会话会失败。

## 失败和所有权

- 在创建线程使用并关闭会话、配置、预算、统计及 `xllm.ModelError`。创建会话可能返回空值，请检查诊断。传入 `openForProfile` 的限制可以收窄模型范围。上下文、输入和输出字段显式置零表示继承。用 `initFromProfile` 开始，可以同时取得模型推荐值，初始化成功会清除原样式与路径。
- `setSummaryStyleCopy` 和 `setSnapshotPathCopy` 分别保存一份独立文本。空串和未指定不同，后者用 `clearSummaryStyle` 和 `clearSnapshotPath`。这些设置不会立即写入文件。创建会话时上游再复制两项文本。`copyConfig` 把会话的生效配置复制回来，分配失败时保留目标原值。
- `getBudget` 和 `getStats` 写入可复用的对象。检查返回值后再读取。会话发生变化后请重新取值。精确用量要先看 `fillExactValid`。追加失败不增加序号，`clear` 清空会话内容并保留配置。
- 本批为 24/97 个会话函数提供语言入口，另有 43 个常量。模型请求、快照、持久化、压缩、回调和工具循环仍有缺口。这些程序均可离线运行。
