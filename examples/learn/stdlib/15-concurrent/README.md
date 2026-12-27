# 通道、任务与工作线程

从一个能暂存一条订单的通道开始。先让同一段代码依次发送和接收，再让两段工作配合。课内的 `assert` 用来核对关键步骤，试着改动数据并观察结果。

## 第一遍让工作线程合计订单

1. **先在同一个线程排队**　[放入并取出 tea](01_channel_value.xl)，[试着再放一件](16_channel_capacity.xl)，再[按顺序取出两件](17_fifo.xl)。记录每次操作前后队列中有几件。
2. **决定什么时候停止**　[关闭后取完存量](19_drain_closed_channel.xl)，再[比较超时和关闭](02_channel_timeout.xl)。只有暂时没等到数据时，后面还可能有新订单。
3. **让另一个线程参与**　[等待线程返回整数](03_wait_for_thread.xl)，再[用事件通知它继续](04_signal_thread.xl)。试着把返回值从 23 改成 24，核对主线程读到的数字。
4. **把通道交给线程**　[用工作线程汇总任务](15_sum_with_worker.xl)。找出谁关闭 `jobs`、谁向 `answers` 发送合计。多加一个 5，预期从 `total=10` 变为 `total=15`。

读完这条路线后，按需要选学下面的取消、任务组或工作池。第一次运行合计程序时可以先略过这些主题。

## 先用一个线程

容量就是在接收方取值之前能暂存的数量。先试一次发送，再尝试塞进第二条订单。第 19 课解释为什么关闭之后还要继续接收。

- [通过有容量的通道发送并取回一个值](01_channel_value.xl)
- [观察容量为一的通道何时已满](16_channel_capacity.xl)
- [按发送顺序取出两个值](17_fifo.xl)
- [取走一个值后再次尝试发送](18_channel_reuse.xl)
- [关闭输入后先读完已排队的值](19_drain_closed_channel.xl)

### 等待多久

`Timeout` 接受还可以等多少毫秒，`Until` 接受一个绝对时刻。零等待也能完成已经就绪的操作。空通道超时之后仍能继续使用，关闭并排空的通道则不会再送来新值。

- [区分通道接收超时与已关闭](02_channel_timeout.xl)
- [给发送操作设置零毫秒等待时间](20_channel_send_timeout.xl)
- [到期时先尝试完成已经就绪的操作](21_channel_expired.xl)
- [让几次操作共用一个截止时刻](22_shared_deadline.xl)

### 不用工作线程也能先算出总数

- [在单个线程里汇总通道中的数量](23_drain_total.xl)

把任务列表改成 `[2, 3, 5, 7]`，预期合计是 17。先在一处确认计算正确，最后再把它移到工作线程。

## 异步接收和取消

`recvAsync` 发起接收，`await` 取得结果。先在容量为零的通道里把双方配对，接着看没有消息时如何返回。之后再引入第三方发出的取消请求。

- [在无缓冲通道上先等待再发送](24_async_handoff.xl)
- [异步接收空通道并检查状态](25_async_timeout.xl)
- [把发出取消和观察取消分开](26_cancel_once.xl)
- [在开始下一步前主动检查取消](27_cancel_checkpoint.xl)
- [取消正在等待的通道接收](13_cancel_channel_wait.xl)

### 父子关系与回调

先从父源取消，再单独取消子源，比较传播方向。需要收到通知时登记回调，提前结束时关闭登记。

- [把取消请求传给子取消源](14_propagate_cancellation.xl)
- [只取消子任务并保留父任务](28_child_cancel.xl)
- [注册回调并确认只执行一次](29_cancel_callback.xl)
- [在取消前撤销回调](30_unsubscribe_cancel.xl)
- [检查取消回调中产生的错误](31_cancel_callback_error.xl)

## 一个操作有几个可能结果

队列有空位就能发送，已经有值就能接收。需要等待时才会遇到超时或取消。第 33 课把两种状态放进同一个程序里，先收到已入队的订单，然后观察下一次等待的结果。

- [对照超时和主动取消](32_channel_cancel_states.xl)
- [取消后仍然可以取走已经就绪的值](33_ready_before_cancel.xl)
- [在满通道上区分超时和取消发送](34_full_cancel.xl)
- [异步发送和接收共享截止时刻](35_async_deadline.xl)
- [取消一个还在等待空位的发送](36_cancel_pending_send.xl)
- [在有限等待中辨认取消与成功](37_async_cancel_limits.xl)

## 在多个操作中选择

### 先学会读取选择结果

先把一次接收描述成一个 `ChannelCase`，再交给 `ChannelSelection` 选择。没有选中时下标为 -1。收到值时要用对应的选项和原通道来取值。第 41 课只让一个通道有数据，因此每次都能预测结果。

- [尝试从空通道选择一个接收操作](38_try_channel_case.xl)
- [从选中的操作取出原类型的值](39_read_selected_case.xl)
- [用发送选项放入一条订单](40_select_send.xl)
- [从两条通道中选择有数据的一条](41_select_two_channels.xl)

### 为整个选择设定时限

先练同步等待，再比较提前登记的异步选择。在设有等待上限的第 46 课中，把 `await pending` 移到发送前，先预测此时谁能把订单放进通道。可以在等待后打印 `first.status == channelStatus.timeout` 核对。

- [对照到期时的空队列和已有的消息](42_select_until.xl)
- [给多个待选操作统一发出取消请求](43_select_cancel.xl)
- [给同一组操作设置等待时间和取消令牌](44_select_cancel_time.xl)
- [先登记选择再异步接收](45_select_async.xl)
- [用有限等待取第一条消息并检查是否还有下一条](46_select_async_deadline.xl)
- [在异步选择开始后取消等待](47_select_async_cancel.xl)
- [比较异步选择的超时与主动取消](48_select_async_limits.xl)

## 线程和共享状态

先等待一个线程返回。需要在多个线程之间共享状态时，可以按场景选择通知、互斥锁或原子计数。

- [等待工作线程并读取返回值](03_wait_for_thread.xl)
- [用事件通知线程继续](04_signal_thread.xl)
- [用互斥锁更新一组共享字段](05_lock_shared_totals.xl)
- [让两个线程原子地累加同一个计数](06_add_atomic_counter.xl)
- [获取并归还信号量的许可](07_borrow_semaphore_slot.xl)
- [让每个线程保存自己的值](08_read_thread_local.xl)

## 任务与结果

### 一次交付，多次读取

`Promise` 由交付结果的一方持有，读取者拿到的是 `Future`。先看正常交付，接着比较取消、关闭和报告错误。这几课手动控制完成时刻，避免在不确定的时间观察状态。

- [观察交付前后的完成状态](49_promise_status.xl)
- [用 Promise 交付一次结果](12_resolve_promise_once.xl)
- [从两个接收端读取同一结果](50_promise_many_readers.xl)
- [为待处理的结果取名并查看完成时间](60_future_name.xl)
- [取消尚未交付的结果](51_cancel_promise.xl)
- [在没有结果时关闭交付端](52_close_promise.xl)
- [区分请求取消和最终取消](53_request_vs_cancel.xl)
- [把校验失败交给等待结果的一方](54_reject_promise.xl)

### 转换、恢复和收尾

第 9 课在成功时转换结果，第 55 课处理失败，第 56 课执行收尾。把三种操作的返回值分别接住，再观察最终的 `await` 得到什么。

- [转换 Future 的成功结果](09_map_future_result.xl)
- [为失败的任务提供后备结果](55_future_error_recovery.xl)
- [在交付结果后执行一次收尾操作](56_future_cleanup.xl)

### 等全部完成，还是先拿到一个结果

故意先完成第二项。比较 `all` 返回的有序数组、`race` 返回的值和 `whenAny` 返回的下标。最后两课中，试着交换先完成的任务，同时把末尾的关闭操作换到另一个交付端。

- [按照提交顺序收集多个结果](57_all_inputs.xl)
- [取得最先完成的结果](58_first_result.xl)
- [找出首先完成的任务下标](59_first_index.xl)

## 一组任务

### 登记和启动

先登记一项自己控制的工作，观察交付前后的活动数量。然后让组启动一个函数，最后把第 10 课中的两个返回值相加。第 63 课尝试登记的第二项会被拒绝，试着把容量从 1 改成 2。

- [查看新任务组能否接收工作](61_group_new.xl)
- [将已有的结果登记到任务组](62_track_future.xl)
- [达到任务组容量后处理拒绝](63_group_capacity.xl)
- [比较交付处理前后的任务组快照](64_group_before_after.xl)
- [让任务组启动一个返回结果的函数](65_group_start.xl)
- [启动并等待一组任务](10_join_task_group.xl)

### 等待完成和取消

留意取消的是等待者还是任务组。第 69 课中等待者停止了等待，生产者仍能交付结果。第 71 课由任务组发出请求，生产者确认后才算取消完成。

- [用异步等待把任务组接入后续计算](66_join_async.xl)
- [首次等待超时后继续交付并重试](67_join_deadline.xl)
- [分别用相对时间和绝对时刻等待](68_group_wait.xl)
- [只取消等待者并保留组内任务](69_group_waiter_cancel.xl)
- [给等待者同时设置截止时刻和令牌](70_group_deadline_cancel.xl)
- [让任务组向交付端请求取消](71_group_cancel.xl)
- [让外部取消源控制任务组](72_parent_cancels_group.xl)

### 关联任务和处理失败

先建立父子关系，再区分关闭、取消和失败。若要在一个成员失败后停止其他工作，可以参考最后一课的取消策略。

- [把子组当作父组的一项工作](73_group_child.xl)
- [为任务组登记上级任务](74_group_parent_future.xl)
- [统计没有交付值就关闭的成员](75_closed_result.xl)
- [定位任务组中第一个失败的成员](76_group_error.xl)
- [一个成员失败时通知其他成员停止](77_group_cancel_on_error.xl)

## 工作池

### 线程、队列和结果

先设定一组工作线程，再提交一个返回面积的函数。第 11 课把同一个面积计算交给两个线程，比较两个结果的对应关系。没有返回值的任务也可以等到它结束。

- [观察工作池在启动前后的变化](78_pool_start.xl)
- [把一个计算交给工作池](79_pool_result.xl)
- [从有界工作池读取多个结果](11_collect_pool_results.xl)
- [等待一个没有返回值的工作](80_pool_no_result.xl)
- [在单个任务的结果中处理错误](81_pool_task_error.xl)

### 控制工作何时结束

第 84 和 85 课使用[事件通知](04_signal_thread.xl)固定工作顺序。工作线程发出 `started` 后等待 `resume`。利用这个间隔，主线程可以确定下一项还在排队，无需靠睡眠猜测时机。

- [为提交的工作附带已取消的令牌](82_pool_cancel_before_start.xl)
- [确认已经完成的退出优先于取消等待](83_pool_orderly_stop.xl)
- [保留正在运行的任务并取消排队项](84_pool_cancel_queue.xl)
- [队列已满时处理提交失败](85_pool_queue_full.xl)
- [用任务组等待工作池产生的结果](86_group_with_pool.xl)

## 不返回结果的回调

当每项工作只更新计数器时，可以直接使用 `Executor`。先做一项，再整批提交。第 88 课中两个类的参数都写成 `(2, 4)`，试着在运行前算出它们各能容纳多少项排队工作。

- [提交一个只更新计数的回调](87_executor_submit.xl)
- [比较两种执行方式的排队容量](88_executor_budget.xl)
- [把三个回调一次交给执行器](89_executor_batch.xl)
- [观察空执行器关闭后的统计](90_executor_idle.xl)

### 取消、失败和拒绝

先观察已经入队但尚未执行的工作如何取消，再看执行中的回调抛错会发生什么。最后尝试提交放不下的一批工作，比较提交总数和实际执行次数。

- [取消排队的回调并放行正在执行的回调](91_executor_cancel.xl)
- [检查执行器记录的第一个错误](92_executor_error.xl)
- [检查批量提交失败后有没有部分执行](93_batch_rejection.xl)

## 综合练习

- [用工作线程汇总任务](15_sum_with_worker.xl)

对比[单线程版本](23_drain_total.xl)。这次容量只有一项，主线程在发送的同时，工作线程已经可以取出任务。主线程发送完毕便关闭输入，工作线程读到关闭状态后再交付总数。给两版添加同一个数量，检查最终合计是否相同。

[返回标准库](../README.md#并发)
