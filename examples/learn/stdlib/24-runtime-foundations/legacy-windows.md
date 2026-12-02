# Windows 运行基础原版范例对照

[返回运行基础课程](README.md)

路径从发布目录的 `examples/foundation/` 开始。先做中列的短课，再运行原版观察组合输出。

| 原版脚本 | 逐课入口 | 原版继续练习 |
| --- | --- | --- |
| `system.xl` | [识别平台](01_identify_the_running_platform.xl)、[查看 ABI](02_read_pointer_width_and_byte_order.xl)、[读取在线 CPU 数](03_read_online_logical_processor_count.xl) | 把 ABI 和系统在线数量一起写到诊断输出。 |
| `memory.xl` | [恢复统计开关](04_restore_the_memory_statistics_switch.xl)、[比较快照](05_compare_two_memory_statistics_snapshots.xl)、[读取限定大小的报告](09_read_a_memory_report_with_a_byte_limit.xl) | 用一份包含零字节的缓冲区触发内存活动，再输出计数和 JSON 报告。 |
| `pools.xl` | [创建池中对象](10_construct_one_object_in_a_typed_pool.xl)、[清空后的外部引用](12_release_the_last_reference_after_clearing_a_pool.xl)、[持有不同类](13_keep_different_types_in_an_object_arena.xl) | 把固定类型池中仍被外部引用的对象交给对象组，观察作用域退出时的析构。 |
