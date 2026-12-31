# xws-group

`import "xws-group" as groups` 管理多个 `xws.Connection`。`Group.open(limit)` 建立连接组，`0` 表示不设置显式上限。重复添加同一连接只占一个位置，关闭组只释放成员引用。

示例命令从配套 SDK 根目录运行。

```sh
./xl run extlibs/xws-group/examples/group_lifecycle.xl
```

示例输出 `0 0 true`，演示空组的稳定快照、封闭新成员和空广播。

```sh
./xl run extlibs/xws-group/examples/broadcast_over_loopback.xl
```

第二例使用配套 `xws-client` 和 HTTP 客户端包，向两个独立回环对端广播并输出 `2 ready`。广播使用调用时的成员快照，之后 `Group.remove` 或 `clear` 不撤销已受理的发送。

`GroupSnapshot.withMember` 在同步回调期间借出连接，`retainMember` 显式取得独立的 `xws.Connection` 原生引用。`GroupOperation.withResult` 借出指定槽位的状态、连接和原生错误。结果及其派生视图在回调结束时失效。`itemFuture` 对同步拒绝返回 `null`，`future` 返回批量完成 Future。`waitForCancel` 支持用标准库 `CancellationToken` 停止等待，`cancel` 向未结束的成员请求取消。

## 遍历广播结果

[逐项统计](examples/inspect_results.xl)用同一个回调检查两次广播。一个成员拒收长消息时输出 `1 1`，改发短消息后输出 `2 0`。下例只查到第一项拒收就停止。

```xl
auto visited = operation.visitResults(func(c_size index, groups.ResultView result) as bool
    if result.state == groups.XWS_GROUP_OP_REJECTED then
        println("rejected", index)
        return false
    end
    return true
end)
```

`visitResults` 按操作提交时的成员顺序同步访问，从下标 0 开始。返回值为实际访问个数，包含返回 `false` 的那一项。空组返回 0。回调抛错会中止遍历并向调用者传播异常。

每项记录的是读取该槽位时的状态。遍历不会等待所有成员完成，可能读到 `XWS_GROUP_OP_PENDING`。需要最终结果时请先调用 `waitFor` 并检查返回值。结果、连接及错误视图仅在当前回调内有效。进入下一个回调时，上一个视图已失效。若要多次遍历，可在循环外保存 `groups.VisitResult`，每次传入同一个回调。

## 共享同一份字节

[共享广播](examples/broadcast_immutable.xl)向两个独立回环对端发送同一份不可变数据，提交后立即改变调用方变量，两个对端仍收到原文。预期输出 `2 shared`。

`sendRefAsync(opcode, payload)`、`textRefAsync(payload)` 和 `binaryRefAsync(payload)` 接受非空 `bytes`。文本必须为 UTF-8。未受理时会释放新增引用。获得操作对象后由原生广播负责保留数据直到最后一个使用者完成，关闭操作句柄不会使已受理的消息失效。需要配套的 `xl6NetRefFromBytesV1` 运行时导出。

空组也可以成功返回操作对象。实际发送数量请查 `accepted` 与 `rejected`，成员的最终结果通过 `withResult` 检查。见[空组和部分拒收测试](test/shared_ref_contract.xl)。

## 检查成员、发送和关闭

`pingAsync` 和 `pongAsync` 的载荷最多 125 字节。关闭帧还要为状态码保留 2 字节，`closeAsync` 的原因文本编码成 UTF-8 后最多 123 字节。这些长度限制对空组也生效。[控制帧边界测试](test/group_failures.xl)先提交超长载荷，再验证处于上限的载荷可以正常提交。测试只在 `waitFor(0)` 已确认完成后调用 `wait()`。

在 SDK 根目录执行 `./xl run extlibs/xws-group/examples/binary_partial.xl`。下列范例通过同目录的 `loopback_members.xl` 建立两个本机对端。每次只需运行一个范例。

| 范例 | 观察结果 | 预期输出 |
|---|---|---|
| [移除与快照](examples/member_snapshot.xl) | 通过另一个组引用移除成员，仍能从快照取得独立连接 | `0 1 first` |
| [二进制广播](examples/binary_partial.xl) | 第二个连接限制为两个字节。批量完成时仍有一个拒绝项，改发两个字节后双方都收到消息 | `1 1` |
| [取消等待](examples/cancel_wait.xl) | 令牌先中止等待。随后取消两个挂起的操作，用保留的句柄读取最终结果 | `0 2` |
| [控制帧](examples/control_frames.xl) | 检查两端的 Ping、Pong 和关闭帧，回送关闭帧后读取远端状态码 | `ping pong 1000` |

## 按值保存单项结果

`GroupOperation.resultStatus(index)` 读取当前槽位的 `State` 和 `HasError`，不保留连接、错误或操作引用。尚未结束时返回 `XWS_GROUP_OP_PENDING`，等待完成后要重新读取。旧值保持不变。下标越界抛出 `RangeError`。

[二进制广播](examples/binary_partial.xl)检查第二项是否同步拒绝。需要查看错误详情或连接状态时，仍使用 `withResult`，并在回调内完成访问。

```sh
python tools/check_xws_group_bench.py --xl /path/to/sdk/xl --linkage static --out /tmp/group-static
```

在仓库根目录执行。换用 `--linkage dynamic` 时指定新的输出目录。两种场景都向两个本地对端发送同一条消息并检查逐项结果，分别测量回调和按值读取。接收端逐帧核对发生在计时区间外。

追加 `--workload result --warm 256` 可单独测量读取两个已完成的结果。发送、等待和两个对端接收都在计时与分配统计之前完成。

读取对照保留四种用法。`callback` 逐项传入函数名，`reuse` 复用一个 `InspectResult`，`status` 只读状态值，`batch` 用一次 `visitResults` 访问两项。预先绑定的回调在计时前创建，四组均核对两个成员的状态和错误标记。
