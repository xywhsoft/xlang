# gpio 2.2.0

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
- `read()` 返回 0 或 1。开启边沿检测后可调用 `waitEdge(timeoutMs)`，返回 0 表示超时，1 表示逻辑上升沿，2 表示逻辑下降沿。超时传 0 可立即轮询。需要时间和序号时改用 `waitEvent(timeoutMs)`，两种调用会依次消耗同一队列的事件。
- 每条线路由一个调用方顺序访问，及时在 finally 中 `close()`。重复关闭安全，关闭后读写抛出 `RuntimeError`。线路释放后的物理状态由内核和硬件决定。详见内核的[申请说明](https://docs.kernel.org/userspace-api/gpio/gpio-v2-get-line-ioctl.html)。

## 同一芯片上的多条线

`inputs(chip,offsets,bias=0,activeLow=false,edges=0)` 和 `outputs(chip,offsets,initial,activeLow=false)` 返回 `LineGroup`。一次申请 1 到 64 条不同的线，方向和选项对整组生效。申请冲突会失败，不能获得部分线路。

下面的函数只读输入。调用前请确认设备和引脚可用。

```xl
import gpio

func readPair(int chip, int first, int second) as array<int>
    auto group = gpio.inputs(chip,[first,second])
    try
        return group.read()
    finally
        group.close()
    end
end
```

- `read()` 返回按申请顺序排列的逻辑值。输出组的初始值和 `write(values,mask=null)` 的两个数组也遵循此顺序，每个数组长度必须等于申请线数，只接受 0 和 1。
- 省略掩码时写入整组。掩码至少要选中一条线。例如偏移为 `[8,3,13]` 时，`group.write([1,0,0],[1,0,1])` 把 8 号线写为逻辑 1，13 号线写为逻辑 0，3 号线保持原值。每次读取或写入使用一次内核调用，电平能否同时变化取决于硬件。
- 输入组可用 `waitEvent(timeoutMs)` 等待任意一条线的事件，`event.offset` 为芯片内偏移。单线与多线使用相同的偏置、边沿和超时设置。用完调用 `close()` 释放整组。

## 记录边沿

在已确认可用的输入线上，使用 `edges=3` 同时监听两个方向。下面的函数等待一秒，超时返回 false，成功时打印逻辑方向、芯片内偏移、单调时钟纳秒数、本次申请的事件序号和缺失数。

```xl
import gpio

func logEdge(gpio.Line line) as bool
    auto event = line.waitEvent(1000)
    if event == null then return false end
    println(event.edge, event.offset, event.timestampNs, event.sequence, event.missed)
    return true
end
```

- `waitEvent(timeoutMs)` 返回 `EdgeEvent?`。超时返回 null，传 0 只检查当前队列，最大等待 2147483647 毫秒。未启用边沿检测或已关闭时抛出 `RuntimeError`。
- `edge` 是逻辑边沿，1 为上升、2 为下降。启用低有效模式时，物理电平上升会报告逻辑下降。`timestampNs` 取自内核的单调时钟，适合计算间隔，不能直接当作日期。字段定义见 [GPIO v2 事件](https://docs.kernel.org/userspace-api/gpio/chardev.html#c.gpio-v2-line-event)。
- `sequence` 是请求内序号，`lineSequence` 是单线序号。例如组内依次收到 12、7、12 号线的前三个事件时，两种序号分别为 1、2、3 和 1、1、2。`missed` 按请求内相邻序号之差计算，第一条从序号 1 起算，按 32 位无符号数回绕。超时不更新序号，`waitEdge` 消耗的事件也会推进序号。序号缺口可用于识别[内核队列溢出](https://docs.kernel.org/userspace-api/gpio/gpio-v2-line-event-read.html)，不能反映设备未检测到的物理变化或区分整圈回绕。

## 构建与验证

[本地范例](examples/demo.xl)只操作模拟器。[单线测试](integration/linux.xl)和[多线测试](integration/groups.xl)只供隔离的 [gpio-sim](https://docs.kernel.org/admin-guide/gpio/gpio-sim.html) 使用。Windows x64 下需要 Python 3.12+、xl、Linux x64 Clang 工具链、QEMU、7-Zip 和 CorePure64-16.2.iso。仓库根目录执行

```powershell
python -B tools/core_package_store.py --check gpio --store D:/xlang-dev-materials/core-extlibs/packages --fetch
```

上面的命令自动清理验证目录，仅保留候选包和小型记录。验证器核对 Fedora 内核、驱动及 Tiny Core 用户空间的哈希。交叉编译用 `--extlibs` 选择解包后的扩展根目录。在无宿主磁盘的虚拟机中创建 64 条模拟线，由独立脚本核对物理电平并改变模拟输入。覆盖低有效输出、独占、释放重用、上拉下拉、双边沿、时间戳、低有效输入、超时和非法操作。另在暂缓读取时连续触发 32 个边沿，核对该内核默认队列中剩余的 16 个事件和首个序号缺口。多线测试核对局部写入、最高位掩码、冲突回滚、跨线序号和按申请顺序读取。真实板卡、其他架构、Linux 本机 JIT 仍需验证。
