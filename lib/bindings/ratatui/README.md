# ratatui 2.0.0

使用 [Ratatui 0.29.0](https://docs.rs/ratatui/0.29.0/ratatui/) 绘制终端组件，使用 [Crossterm 0.28.1](https://docs.rs/crossterm/0.28.1/crossterm/) 接收键盘和窗口事件。可离屏绘制，也可在交互式终端全屏刷新。

## 交互范例

```powershell
xl run lib/bindings/ratatui/examples/choose.xl
xl run lib/bindings/ratatui/examples/choose.xl -- --snapshot
```

[菜单](examples/choose.xl) 使用上下方向键或 j、k 选择，回车确认，q、Esc 或 Ctrl+C 退出。第二条命令可用于标准输出重定向的环境。

## 离屏绘制

```xl
import ratatui

func main(...) as int
    auto frame = ratatui.Frame(28, 5)
    frame.block(frame.area(), " 采集进度 ")
    frame.paragraph(ratatui.Rect(2, 1, 24, 1), "春茶", 2, 1)
    frame.gauge(ratatui.Rect(2, 3, 24, 1), 3.0, 4.0)
    println(frame.snapshot())
    frame.close()
    return 0
end
```

- `Rect(x, y, width, height)` 按终端单元格计数，左上角为 (0, 0)。`area().inner()` 向内缩一格。组件区域须完整落在画布内。单帧最多 512 列、256 行，总计不超过 65535 格。
- `block` 绘制边框和标题，`paragraph` 自动折行，`list` 支持选择滚动，`table` 接受等列数的字符串二维数组，`gauge` 显示进度，`tabs` 绘制选项卡。索引从 0 开始，传 -1 可取消选择。列表、表格和选项卡最多 4096 项，表格最多 64 列。单个组件的文本载荷最多 65536 字节，禁止嵌入终端控制序列。
- `fg` 接受 0 到 255 的索引色，-1 使用默认颜色。段落的 `modifier` 支持常规、加粗、斜体、下划线和反显。保留已有 5 个辅助接口。颜色和样式的实际呈现取决于终端。
- `row(i)` 和 `snapshot()` 以纯文字保留尾部空格与宽字符位置。再次绘制到同一帧前用 `clear()` 清空。关闭后访问抛出 `RuntimeError`，越界或非法文本抛出 `ValueError`。

## 交互会话

`Terminal()` 要求标准输入和输出连接到终端，同一进程一次打开一个会话。构造时切换到备用屏幕并进入原始输入模式。在 `finally` 中调用 `close()`，恢复光标、屏幕和输入模式。重复关闭安全。建议在同一线程依次读取和绘制。

`term.frame()` 创建符合当前尺寸的新画布。`term.draw(frame)` 执行差异刷新。若尺寸已变化会返回 false，应重新获取画布并重绘。`term.readKey(timeoutMs=1000)` 等待 0 到 60000 毫秒，返回普通字符、方向键名、enter、esc、ctrl+c、resize 或 timeout 等。当前没有鼠标与粘贴事件接口。

## 构建与验证

使用 Python 3.12 以上和 Rust 1.88 以上。Windows 使用 x86_64-pc-windows-gnu 工具链，确保 rustc 和 cargo 在 PATH 内，并将 Cargo 缓存放在仓库之外。

```powershell
python -B tools/check_ratatui_extlib.py --work D:/xlang-dev-materials/core-extlibs --fetch --verify-rebuild
```

验证器按 Cargo.lock 获取依赖，保留许可与第三方声明。测试覆盖六种组件、中文宽字符、组合字符、越界、重定向及关闭后的访问。[伪终端驱动](integration/driver.xl) 等待菜单绘制完成后发送 j 和回车，核对进度条重绘、光标恢复与最终选择。JIT 和 AOT 分别验证，再从另一个目录重新编译并比较归档。

将 `XLANG_PACKAGE_PATH` 指向对应构建的 `unpacked/extlibs` 后试用。部署 AOT 程序时将包内动态库放在程序旁。运行时无需 Rust。
