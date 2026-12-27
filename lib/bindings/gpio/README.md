# gpio 2.0.0

`gpio.init()` 保留 1.x 的 64 引脚内存模拟器。Linux 设备接口使用[字符设备 v2](https://docs.kernel.org/userspace-api/gpio/chardev.html)，不依赖常驻服务或额外动态库。设备接口只能在构建时包含 Linux GPIO v2 头文件的目标上使用。其他平台调用时会抛出 `RuntimeError`，不会操作模拟器。

## 读取设备

```xl
import gpio

if gpio.hasLinuxBackend()
    println(gpio.lineCount(0))
    auto line = gpio.input(0,5)
    try
        println(line.read())
    finally
        line.close()
    end
end
```

这里假定已确认 `/dev/gpiochip0` 的偏移 5 可作为输入。调用前核实设备、权限、引脚功能与电气限制。编号是芯片设备号和芯片内偏移，不是板上排针号。不要在未知线路上尝试输出。应用需管理实际板卡的复用和供电。

- `hasLinuxBackend()` 只反映编译能力。`lineCount(chip)` 打开对应字符设备并读取线路数。设备不存在、权限不足、线路已占用或驱动不支持所请求配置等系统错误会抛出 `IOError`，包含 errno。
- `input(chip,offset,bias=0,activeLow=false,edges=0)` 申请一条输入线。bias 取 0、1、2、3，依次表示保持、上拉、下拉、关闭偏置。edges 取 0、1、2、3，依次表示关闭、上升沿、下降沿、双边沿。偏置支持取决于设备。
- `output(chip,offset,initial,activeLow=false)` 申请一条输出线，申请时同时传入初始逻辑值。可调用 `write(0)`、`write(1)` 和 `toggle()`。翻转是读取后写入，不能用于原子更新。activeLow 为 true 时逻辑 1 对应低电平。
- `read()` 返回 0 或 1。开启边沿检测后可调用 `waitEdge(timeoutMs)`，返回 0 表示超时，1 表示逻辑上升沿，2 表示逻辑下降沿。超时传 0 可立即轮询。当前没有暴露时间戳和队列溢出统计。
- 每条线路由一个调用方顺序访问，及时在 finally 中 `close()`。重复关闭安全，关闭后读写抛出 `RuntimeError`。线路释放后的物理状态由内核和硬件决定。详见内核的[申请说明](https://docs.kernel.org/userspace-api/gpio/gpio-v2-get-line-ioctl.html)。

## 构建与验证

[本地范例](examples/demo.xl)只操作模拟器。[Linux 设备测试](integration/linux.xl)只供隔离的 [gpio-sim](https://docs.kernel.org/admin-guide/gpio/gpio-sim.html) 使用。Windows x64 下需要 Python 3.12+、xl、Linux x64 Clang 工具链、QEMU、7-Zip 和 CorePure64-16.2.iso。仓库根目录执行

```powershell
python -B tools/check_gpio_extlib.py --work C:/xlang-dev-materials/core-extlibs --fetch --verify-rebuild
```

可用 `--vm` 指定含 ISO 及 qemu 子目录的路径，用 `--seven` 指定 7z.exe。验证器核对 Fedora 内核、驱动及 Tiny Core 用户空间的哈希。交叉编译用 `--extlibs` 选择解包后的扩展根目录。在无宿主磁盘的虚拟机中创建 16 条模拟线，由独立脚本核对物理电平并改变模拟输入。覆盖低有效输出、独占、释放重用、上拉下拉、双边沿、超时和非法操作。真实板卡、其他架构、Linux 本机 JIT 仍需验证。
