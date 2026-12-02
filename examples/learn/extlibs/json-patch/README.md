# JSON 指针、补丁和合并

使用 Windows 或 Linux x64 的 xlang 0.6.2 和 `json.patch` 1.0.0（ABI 1）。各课使用固定的内存文档，按课首命令运行。 [启动命令](../../README.md#开始运行)

## 查找值

1. [沿嵌套路径读取端口](01_nested_pointer.xl)
1. [为含斜线和波浪号的键编码指针](03_encode_special_characters_in_a_pointer.xl)
1. [区分根指针与空字符串字段](04_distinguish_the_root_from_an_empty_key.xl)
1. [区分空值和缺失字段](05_tell_a_null_value_from_a_missing_field.xl)

空指针指向整个文档，`/` 指向空字符串键。键中的斜线和波浪号分别编码为 `~1` 和 `~0`。 [JSON Pointer](https://www.rfc-editor.org/rfc/rfc6901.html#section-4)

## 按顺序应用补丁

1. [用 add 在数组末尾添加元素](06_append_an_item_to_a_json_array.xl)
1. [删除数组元素后读取左移的下标](07_remove_an_item_and_observe_shifted_indexes.xl)
1. [复制子树后单独改动副本](08_copy_a_subtree_then_edit_the_copy.xl)
1. [移动数组元素后读取两个位置](09_move_an_array_item_to_a_new_index.xl)
1. [核对修订号后再修改文档](10_apply_an_update_only_after_a_revision_test.xl)
1. [在后续校验失败后读取原文档](11_keep_the_input_when_a_later_test_fails.xl)

数组下标从零开始。`add` 可用 `-` 追加，`move` 先移除原元素，再按结果数组的下标插入。`test` 可以放在修改前检验条件。课例用失败的 `test` 核对原文档仍然可读。 [JSON Patch](https://www.rfc-editor.org/rfc/rfc6902.html#section-4)

## 合并和单字段编辑

1. [用自定义值覆盖默认值](02_merge_defaults.xl)
1. [用合并补丁中的 null 移除字段](12_remove_a_field_with_a_merge_patch.xl)
1. [通过合并补丁替换整个数组](13_replace_an_array_with_a_merge_patch.xl)
1. [沿指针设置和移除一个字段](14_set_then_remove_one_value_by_pointer.xl)

合并补丁中的 `null` 会移除同名字段，数组值整体替换。需要按下标编辑数组时，使用补丁操作。 [JSON Merge Patch](https://www.rfc-editor.org/rfc/rfc7396.html#section-2)

## 包内范例

包内 `extlibs/json.patch/examples/` 还提供以下完整程序。

| 原版脚本 | 逐课入口 |
| --- | --- |
| `basic.xl` | [查找嵌套字段](01_nested_pointer.xl)、[合并默认值](02_merge_defaults.xl) |
| `pointer_text.xl` | [编码带斜线或波浪号的键](03_encode_special_characters_in_a_pointer.xl) |
| `relocate.xl` | [复制子树](08_copy_a_subtree_then_edit_the_copy.xl)、[移动数组项](09_move_an_array_item_to_a_new_index.xl) |
| `guarded_update.xl` | [校验修订号](10_apply_an_update_only_after_a_revision_test.xl)、[处理失败](11_keep_the_input_when_a_later_test_fails.xl) |
| `workflow.xl` | [添加数组项](06_append_an_item_to_a_json_array.xl)、[沿指针设置和移除](14_set_then_remove_one_value_by_pointer.xl) |
