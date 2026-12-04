# floatEnv 快照线程生命周期

平台线程 ID 会复用。浮点快照现在用原生线程局部槽中的令牌确认归属。一个包实例只在至少有一个快照时占用一个槽，其中没有堆指针和线程退出回调；最后的快照可由任意线程销毁并归还槽位。使用 XRT 短锁维护捕获/销毁的槽生命周期，已持有快照的恢复和就地 hold 不取共享锁。浮点运算与公开 API/ABI 不变，包的显式 XRT 依赖改为 `XRT_MODULE_SPIN`。

Linux 原始 C 夹具观察到 16 次配对中有 13 次平台 ID 复用，旧版只拒绝 3 次。候选包双端测试 16 组先后线程及 4096 次槽位回收；失败的跨线程操作不得改变当前舍入和异常标志。双语范例展示存活线程重复恢复。Windows 编译器的直接静态 TLS 探针另行记录，本方案不使用该路径，不修改编译器。

两份补丁先用 `git -c core.autocrlf=false -c core.whitespace=cr-at-eol apply --check --unidiff-zero <补丁绝对路径>` 核对，然后去掉 `--check` 应用。`package.patch` 根目录是 `release/<平台>/extlibs/floatEnv`；`central-example.patch` 根目录是 `release/<平台>`。[验收收据](../../../release-materials/provenance/floatenv-thread-lifetime-20261204.json)。
