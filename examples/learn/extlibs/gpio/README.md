# GPIO 模拟引脚

使用带 GPIO 的 Windows x64 发行目录。课程在内存中维护引脚状态，可以在桌面机上观察方向、电平和释放过程。

## GPIO 的引脚状态

先看引脚导出前后读到的方向，再切为输出并翻转电平。第三课观察输入引脚的上拉和下拉。程序在 `finally` 中解除导出。

- [观察模拟引脚的导出和释放](01_export_and_release_a_simulated_pin.xl)
- [翻转模拟输出并读回电平](02_toggle_an_output_and_read_back.xl)
- [比较输入引脚的上下拉](03_compare_input_pull_settings.xl)

当前发行包的 `write` 和 `isExported` 在 xlang 中声明为布尔结果，原生实现返回整数。直接使用会在 JIT 或独立构建阶段报类型冲突。本路线使用已通过验收的方向、翻转和读取接口。

在 Windows 发行目录中运行一课，例如：

```powershell
.\xl.exe run examples/learn/extlibs/gpio/01_export_and_release_a_simulated_pin.xl
```
