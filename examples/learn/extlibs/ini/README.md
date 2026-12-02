# 读取和更新 INI 配置

先定位节与键，再决定缺省值、大小写和覆盖规则，最后练习插值、更新和写回。需要 Windows 或 Linux 发布目录中的 INI 1.0.0（ABI 1）。文件课需要可写临时目录。[启动命令](../../README.md#开始运行)

各课在 `main` 内创建配置对象，在函数返回时结束其作用域。

## 读出设置

1. [从 INI 节读取整数](01_read_port.xl)
2. [给缺失的键提供默认值](02_default_value.xl)
3. [区分全局键和节内同名键](03_read_global_and_section_values.xl)
4. [列出一个节中的键和值](04_list_keys_in_a_section.xl)
5. [读取布尔值并处理无效文本](07_read_a_boolean_and_handle_invalid_text.xl)
6. [读取使用小数点的配置数字](16_read_a_decimal_with_a_dot.xl)

## 选择查找和覆盖规则

1. [选择是否区分大小写](05_choose_case_sensitive_lookup.xl)
2. [显式允许后一次设置覆盖前一次](06_allow_an_explicit_override.xl)
3. [删除设置后回到默认值](15_remove_a_key_and_use_a_default.xl)

默认区分大小写，并拒绝重复键。用 `caseSensitive = false` 启用 ASCII 大小写无关匹配，用 `strictDuplicates = false` 允许同一键最后一次赋值生效。

## 展开引用

1. [在读取时引用同一节的键](08_expand_a_reference_in_the_same_section.xl)
2. [引用全局键和其他节的键](09_reference_global_and_other_sections.xl)
3. [更新键后重新读取插值结果](11_recompute_a_value_after_setting_a_key.xl)
4. [修复循环后重新读取](10_recover_from_an_interpolation_cycle.xl)

默认读取原文。设置 `interpolation = true` 后，`get` 会在每次读取时按当前配置展开引用。`${key}` 查找当前节，`${.key}` 查找全局键，`${section.key}` 查找指定节。

## 更新和写回

1. [超过单项字节限额时保留原值](12_preserve_a_value_after_a_bounded_update.xl)
2. [写出并读回带缩进续行的值](13_round_trip_an_indented_continuation.xl)
3. [保存并加载一个临时 INI 文件](14_save_and_reload_a_configuration_file.xl)

发布目录中的原版 `examples/extlibs/data_format/ini.xl` 将读取、更新、插值与文件保存串在一起。扩展包内的 `examples/profiles.xl`、`examples/interpolation_chain.xl` 与 `examples/bounded_updates.xl` 可用作组合练习。
