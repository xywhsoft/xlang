# Linux 根级原版范例

这三个原版脚本位于 Linux x64 发布目录的 `examples/` 顶层。按对照表选一节短课，掌握用到的写法后，再从发布目录用 `./xl run examples/<脚本名>` 运行原版。

| 原版脚本 | 建议先学 | 运行原版时观察什么 |
| --- | --- | --- |
| `class_c_export.xl` | [类方法](language/06-objects/02_method.xl)、[导出函数](language/08-interop/02_export_function.xl)、[导出成对返回值](language/08-interop/03_export_pair.xl) | `Gauge` 累加一次后返回 `41` 和 `82`，断言通过后打印 `class_c_export ok`。可用下面的命令查看导出的类方法在 C 头文件中如何声明。 |
| `copy_clone.xl` | [共享对象引用](language/06-objects/14_share_object_reference.xl)、[复制与深克隆](language/06-objects/15_copy_and_clone_nested_values.xl) | 修改原对象后，副本共享内部数组，深克隆的数组仍保留原值。断言通过时退出码为 0，终端无输出。 |
| `stdlib_fs_advanced.xl` | [原子写入](stdlib/03-files/08_replace_text_atomically.xl)、[从目录根打开文件](stdlib/03-files/13_open_file_relative_to_root.xl)、[遍历目录](stdlib/03-files/12_skip_directory_during_walk.xl) | 临时目录需要支持硬链接。原版核对文件字节、元数据、遍历、目录复制与硬链接后打印 `advanced filesystem example ok`。`platformObjects` 中的权限、符号链接和 FIFO 操作需要显式调用。 |

原版末尾的顶层断言用于独立运行。共享库构建只接受声明。下面的命令将声明复制到临时目录，在那里生成 `gauge.h` 与 `libgauge.so`。从 Linux 发布目录运行。

```sh
work=$(mktemp -d)
awk '/^Gauge gauge = / { exit } { print }' examples/class_c_export.xl > "$work/gauge.xl"
./xl build "$work/gauge.xl" -shared --emit-header "$work/gauge.h" -o "$work/libgauge.so"
cat "$work/gauge.h"
```
