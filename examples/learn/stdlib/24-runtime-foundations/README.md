# 运行环境、内存诊断和对象池

使用 Windows 或 Linux x64 发行目录。应用服务和内存回收练习使用 xlang 0.8.0 的接口。从对应的发布目录用 `./xl.exe run` 或 `./xl run` 加上课首路径。 [启动命令](../../README.md#开始运行)

## 运行环境

1. [识别正在运行程序的平台](01_identify_the_running_platform.xl)
1. [读取进程指针宽度和字节序](02_read_pointer_width_and_byte_order.xl)
1. [查询系统在线逻辑处理器数](03_read_online_logical_processor_count.xl)

`os.architecture()`、`os.pointerBits()` 和 `os.littleEndian()` 描述实际执行代码的进程。在线逻辑处理器数由系统报告。进程可用的 CPU 还取决于亲和性和容器配额。

## 应用目录与服务

从普通桌面程序查询资源目录，再区分数据、配置、缓存和临时目录。路径练习不会创建目录或读取其中的文件。不要假定每个宿主都提供相同的服务。

- [比较资源目录与可移植数据目录](16_resource_directory.xl)
- [为不同用途选择宿主提供的目录](17_app_paths.xl)
- [区分服务可用性和应用权限](18_host_capabilities.xl)
- [读取普通桌面程序的生命周期状态](19_lifecycle.xl)
- [在打开链接前处理无效输入](20_uri_validation.xl)

## 内存统计和诊断

1. [在结束时恢复进程的内存统计开关](04_restore_the_memory_statistics_switch.xl)
1. [为同一进程取得两份独立统计快照](05_compare_two_memory_statistics_snapshots.xl)
1. [读取大小类步长和上限](06_read_the_memory_size_class_table.xl)
1. [处理大小类下标越界](07_handle_an_invalid_memory_size_class_index.xl)
1. [观察宿主配置的内存调试状态](08_read_the_memory_debug_configuration.xl)
1. [读取 JSON 内存报告并处理长度上限](09_read_a_memory_report_with_a_byte_limit.xl)

`memory.enableStats()` 会影响同一进程中的内存统计。修改开关前保存原值，并在 `finally` 恢复。`memory.stats()` 返回读取时刻的只读快照，差值反映采样间隔内的进程活动。大小类下标从零开始。

内存调试由宿主配置。`debugSnapshot()` 可以读取当前状态，`reportJson(limit)` 用字节数限制报告文本。报告可能包含进程诊断信息，课例只校验结构。

- [读取文本内存报告并限制字节数](21_memory_text_report.xl)
- [为独立测量重新开始内存计数](22_restart_counters.xl)

### 看懂计数和峰值

第 27 至 30 课只在测量区间打开统计，并在结束时恢复原开关。先比较分配次数和字节数，再观察扩容、分配路径和大小类。计数属于整个进程，不能把差值全部归给某一行代码。改动容量后可以输出前后差值，比较同一程序的两次运行。

- [比较分配次数和累计分配字节数](27_measure_calls.xl)
- [给缓冲区追加内容并观察重新分配](28_buffer_growth.xl)
- [对照内存池和直接分配路径](29_allocation_paths.xl)
- [定位大小类表的第一项和最后一项](30_size_class.xl)

调试快照由宿主提供。先确认当前用量是否不超过峰值，再检查调试开关。第 33 课输出 `true` 只说明当前分支的检查通过。若没有启用调试，这个结果只能确认开关状态一致。

- [比较当前分配与峰值的关系](31_debug_peak.xl)
- [在同一份快照中比较临时空间的用量与峰值](32_temporary_storage.xl)
- [区分调试未启用和启用后没有错误](33_memory_diagnostics.xl)

### 批量任务结束后归还空闲内存

使用带 XRT 2.1 的 xlang 0.8.0 时，可以在临时对象离开作用域后调用一次 `memory.trim()`。
它返回归还给底层分配器的完整内存区段数。默认 JIT 宿主编入了内存调试模块，返回 0。
用 `xl build` 生成的程序在没有空闲区段时也会返回 0。已分配的对象仍可继续使用。

```xl
import memory

auto buffer = Buffer("receipt")
c_size spans = memory.trim()
assert buffer.text() == "receipt"
println(spans)
```

- [归还空闲内存后继续使用原有对象](23_trim_idle_memory.xl)

## 用模拟宿主练习交互服务

先看[调用 C 函数](../../language/08-interop/01_call_c.xl)。本组需要把 [lesson_host.c](lesson_host.c) 与每课的 xlang 文件一同传给编译器，课首已给出完整命令。三个示例分别启动独立进程，宿主仅使用内存里的测试数据。

- [用模拟剪贴板保存并读回文字](24_mock_clipboard.xl)
- [分别处理选择文件和取消操作](25_mock_picker.xl)
- [检查宿主是否接受链接请求](26_mock_uri.xl)

**练习**　让模拟文件选择器第一次就返回空字符串，预测程序会显示几行。保留宿主检查，避免改动触及系统服务。

## 批量管理对象引用

1. [用工厂在固定类型对象池创建对象](10_construct_one_object_in_a_typed_pool.xl)
1. [区分池中的引用数和对象数](11_count_repeated_references_in_a_pool.xl)
1. [清空池后继续使用外部引用](12_release_the_last_reference_after_clearing_a_pool.xl)
1. [让同一个对象组持有不同类](13_keep_different_types_in_an_object_arena.xl)
1. [处理工厂失败并复用对象池](14_retry_after_a_pool_factory_throws.xl)
1. [识别对象池关闭后的准入错误](15_reject_new_objects_after_closing_a_pool.xl)

`ObjectPool<T>` 持有同一个类的对象，`ObjectArena` 可以持有不同类。`keep` 每调一次增加一条持有的引用。`clear` 释放组内的引用并返回释放数量，外部引用继续有效。`close` 使池拒绝新的对象，可重复调用。应在创建线程操作池。

接着可复习[对象离开作用域时的清理](../../language/06-objects/24_release_base_and_derived.xl)，或打开 [Windows 原版范例对照](legacy-windows.md)。
