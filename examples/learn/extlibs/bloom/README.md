# Bloom 过滤器查询、状态和删除

使用 Windows x64 发行目录中的 xlang 0.6.2 和 Bloom 1.0.0（ABI 1）。课程使用固定键和内存中的状态，按课首命令运行。 [启动命令](../../README.md#开始运行)

## 先筛候选，再查精确记录

1. [用过滤器排除缺失键](01_screen_missing_keys.xl)
1. [用精确记录核对一次误判](02_confirm_a_filter_hit.xl)
1. [看重复插入怎样影响计数](03_observe_that_count_tracks_insert_calls.xl)
1. [比较全部候选与任一候选](04_compare_all_and_any_queries.xl)
1. [观察重复插入后的填充估计](12_compare_fill_based_estimates_after_a_duplicate.xl)

标准过滤器的 `contains` 返回 `true` 表示可能存在。要确认键是否真的出现过，还要查精确记录。`count` 累计本对象的插入调用，填充率估计另由 `estimatedCount` 和 `estimatedFpp` 提供。 [Bloom 过滤器原理](https://redis.io/docs/latest/develop/data-types/probabilistic/bloom-filter/)

## 保存状态、复制和合并

1. [清空副本并保留原过滤器](05_clear_a_clone_without_changing_the_original.xl)
1. [从序列化状态恢复查询](06_restore_a_filter_from_its_serialized_state.xl)
1. [合并兼容过滤器后检查本地计数](07_merge_compatible_filters_without_adding_counts.xl)
1. [拒绝维度不同的合并](08_keep_the_left_filter_when_dimensions_differ.xl)
1. [拒绝截断状态后恢复完整快照](09_reject_a_truncated_filter_snapshot.xl)

序列化保存过滤器状态。合并需要相同的位数与探针数，成功后仍按各对象自己的插入操作解释 `count`。

## 计数过滤器与逐次删除

1. [逐次删除两次已知插入](10_remove_two_recorded_insertions_one_at_a_time.xl)
1. [恢复计数状态后继续删除](11_restore_counting_state_before_removing_an_entry.xl)

删除以应用实际记录的插入与未删除次数为依据。当前计数版每槽最多记 15 次，达到上限后的额外插入次数无法由后续删除恢复。 [Windows 原版对照](../legacy-topics.md)
