# Windows OP 窗口、图像与本进程样本

从查询上下文、显示尺寸开始，再建立窗口绑定并核对客户区坐标。图像课逐项练习颜色、搜索边界、内存截图和 BMP 模板。输入课读取本程序隐藏窗口收到的消息。最后两课用 C 提供本进程内一段固定文本，练习按字节读取和搜索。

使用 Windows x64 发行版的 xlang 0.6.2 和 OP 1.0.0（ABI 1）。第 05 至 16 课需要 Win32 桌面会话。第 09 至 14 课打开一个不抢占焦点的 8×6 像素窗口，再通过 GDI 读取自绘像素。其余窗口课使用隐藏窗口。`native_sample_window.c` 负责创建窗口和绘制固定色块，`window_sample.xl` 负责绑定、解绑定和窗口清理。第 17、18 课只链接 `text_sample.c`，无需桌面绘制。

从发行根目录运行颜色课，依次输出 `8x6` 和 `D04020 000000`。每份源码的开头给出自己的完整命令、固定输出和一项修改练习。

```powershell
./xl.exe run examples/learn/extlibs/op/09_sample_rgb_on_either_side_of_a_boundary.xl examples/learn/extlibs/op/native_sample_window.c
```

## 上下文和窗口

| 课程 | 观察点 |
| --- | --- |
| [读取新建操作上下文的绑定状态](01_read_an_unbound_context_state.xl) | 分别读取是否绑定和已绑定的句柄。 |
| [把显示尺寸拆成宽高字段](02_read_a_display_extent_as_dimensions.xl) | 按 `x` 拆分返回值，再核对字段。 |
| [验证闭区间里的随机整数](03_sample_an_inclusive_integer_interval.xl) | 用上下界验证范围，固定区间给出确切输出。 |
| [处理随机整数区间的上下界顺序错误](04_handle_a_reversed_random_interval.xl) | 捕获错误后用正确区间重试。 |
| [读回测试窗口的 UTF-8 标题](05_read_back_the_title_of_an_owned_window.xl) | 只修改例程自己创建的窗口标题。 |
| [在窗口坐标和屏幕坐标之间往返](06_round_trip_a_client_coordinate.xl) | 用 `clientToScreen` 和 `screenToClient` 验证两个坐标系的转换。 |
| [销毁窗口前解除 OP 绑定](07_unbind_before_destroying_the_window.xl) | 在 `finally` 中解除绑定。 |
| [显示模式错误后检查原有绑定](08_keep_a_binding_after_an_unknown_display_mode.xl) | 模式设置失败后重新读取窗口句柄。 |

## 捕获与匹配

| 课程 | 观察点 |
| --- | --- |
| [读取色块内外的 RGB 值](09_sample_rgb_on_either_side_of_a_boundary.xl) | 先读取帧尺寸，再对比色块与背景。 |
| [按闭区间统计颜色命中数](10_count_matches_in_an_inclusive_region.xl) | 核对右端和下端也参与匹配。 |
| [定位完全匹配的色块左上角](11_find_the_top_left_of_a_color_block.xl) | 比较按指定尺寸命中与空结果。 |
| [拆开内存帧的尺寸与 BGR 像素](12_decode_the_dimensions_and_bgr_of_a_crop.xl) | 裁剪用半开区间。每像素有八个十六进制字符。 |
| [把临时 BMP 与原窗口像素比较](13_compare_a_saved_crop_against_the_same_pixels.xl) | 保存临时图像，比较像素，释放后清除文件。 |
| [拆开模板列表的命中编号与坐标](14_read_the_template_index_and_match_coordinates.xl) | 模板列表由 `|` 分隔，结果包含模板编号和位置。 |

Win32 的客户区以左上角为原点。OP 的颜色搜索与图像裁剪对右下边界有不同约定，分别在第 10 和第 12 课核对。内存截图以行序保存 BGRA，夹具使用 GDI 打印客户区。 [Win32 客户区坐标](https://learn.microsoft.com/windows/win32/api/winuser/nf-winuser-getclientrect) · [设备无关位图](https://learn.microsoft.com/en-us/windows/win32/gdi/device-independent-bitmaps)

OP 匹配时跳过模板中 alpha 为零的像素。第 13、14 课把刚生成的 BMP 的 alpha 明确设为不透明，再比较色块与背景，确保像素真正参与匹配。

## 窗口消息与本进程样本

| 课程 | 观察点 |
| --- | --- |
| [从自有窗口读取客户区鼠标消息](15_read_a_mouse_message_from_the_sample_window.xl) | 向本课隐藏窗口发送消息，再读回客户区坐标。 |
| [从自有窗口读取字符的 UTF-16 单元](16_read_utf16_from_a_posted_character.xl) | 比较 ASCII 字符和需要两个 UTF-16 单元的字符。 |
| [按字节读取本进程的 UTF-8 样本](17_read_a_known_utf8_range_in_this_process.xl) | PID、起始地址与可读长度由链接到同一进程的夹具提供。 |
| [在自有样本的半开区间内找字节前缀](18_search_for_a_prefix_in_the_owned_sample.xl) | 改变样本范围的排他终点，区分完整匹配和未命中。 |

原版交互脚本会替换剪贴板文本并移动鼠标，启动前要求显式参数。交付验收覆盖它的启动守卫。原版内存脚本可与随包的 C 辅助源码一起运行，结果取决于链接的样本文本。 [原版对照](../legacy-topics.md)
