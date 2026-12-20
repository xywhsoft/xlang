# xws-group

`import "xws-group" as groups` 管理多个 `xws.Connection`。`Group.open(limit)` 建立连接组，`0` 表示不设置显式上限。重复添加同一连接只占一个位置，关闭组只释放成员引用。

```powershell
xl run lib/bindings/xws-group/examples/group_lifecycle.xl
```

示例输出 `0 0 true`，演示空组的稳定快照、封闭新成员和空广播。

```powershell
xl run lib/bindings/xws-group/examples/broadcast_over_loopback.xl
```

第二例使用配套 `xws-client` 和 HTTP 客户端包，向两个独立回环对端广播并输出 `2 ready`。广播使用调用时的成员快照，之后 `Group.remove` 或 `clear` 不撤销已受理的发送。

`GroupSnapshot.withMember` 在同步回调期间借出连接，`retainMember` 显式取得独立的 `xws.Connection` 原生引用。`GroupOperation.withResult` 借出指定槽位的状态、连接和原生错误。结果及其派生视图在回调结束时失效。`itemFuture` 对同步拒绝返回 `null`，`future` 返回批量完成 Future。`waitForCancel` 支持用标准库 `CancellationToken` 停止等待，`cancel` 向未结束的成员请求取消。

## 共享同一份字节

[共享广播](examples/broadcast_immutable.xl)向两个独立回环对端发送同一份不可变数据，提交后立即改变调用方变量，两个对端仍收到原文。预期输出 `2 shared`。

`sendRefAsync(opcode, payload)`、`textRefAsync(payload)` 和 `binaryRefAsync(payload)` 接受非空 `bytes`。文本必须为 UTF-8。未受理时会释放新增引用。获得操作对象后由原生广播负责保留数据直到最后一个使用者完成，关闭操作句柄不会使已受理的消息失效。需要配套的 `xl6NetRefFromBytesV1` 运行时导出。

空组也可以成功返回操作对象。实际发送数量请查 `accepted` 与 `rejected`，成员的最终结果通过 `withResult` 检查。见[空组和部分拒收测试](test/shared_ref_contract.xl)。
