# Aho-Corasick 多模式匹配

使用 Windows x64 发行目录中的 xlang 0.6.2 和 `aho_corasick` 1.0.0（ABI 1）。课程自带输入，按课首命令运行。 [启动命令](../../README.md#开始运行)

## 从关键词到匹配结果

1. [查找关键词的 UTF-8 字节区间](01_find_keyword_offsets.xl)
1. [比较普通搜索与即时回调的顺序](03_compare_search_order_with_scan_order.xl)
1. [逐项加入模式再构建自动机](04_build_a_matcher_from_added_patterns.xl)
1. [处理首个匹配缺失时的空值](05_handle_a_missing_first_match.xl)
1. [观察忽略大小写的 ASCII 边界](06_observe_the_ascii_case_folding_boundary.xl)
1. [统计所有重叠命中](14_count_overlapping_matches_without_collecting_them.xl)

`search` 按匹配起点、终点和模式注册顺序排列。即时回调的 `scan` 随扫描进度交付命中。两种接口都报告从零开始的 UTF-8 字节位置。 [Aho 和 Corasick 的原始论文](https://doi.org/10.1145/360825.360855)

## 替换、标记和遮盖

1. [比较重叠区间与相邻区间的替换](07_replace_overlapping_and_adjacent_matches.xl)
1. [给一组重叠命中加一对标记](08_highlight_one_overlapping_span.xl)
1. [按 Unicode 标量数遮盖命中](09_mask_unicode_matches_by_character_count.xl)
1. [按最左起点和最长模式交给替换回调](10_replace_the_longest_match_at_each_leftmost_position.xl)

`replace`、`highlight` 和 `mask` 合并重叠区间。`replaceWith` 选取最靠左的起点，并把该起点的最长模式交给回调。

## 分块、暂停和预算

1. [保留跨分块的部分匹配](02_scan_across_chunks.xl)
1. [暂停回调后继续当前分块](11_resume_after_pausing_a_chunk_callback.xl)
1. [重置后从新记录的起点计数](12_reset_an_incomplete_stream_before_the_next_record.xl)
1. [分块超出预算后缩短输入再试](13_retry_a_chunk_within_the_input_budget.xl)

用 `words.scanner()` 创建扫描器。回调返回 `false` 时先用 `resume` 继续当前分块。处理独立记录时可以重置扫描状态和累计偏移。 [Windows 原版对照](../legacy-topics.md)
