# GPIO 与 USB 的模拟设备

使用带 GPIO 和 libusb 1.0.0 的 Windows x64 发行目录。这两个包在课程中使用内存里的引脚状态和设备清单。可以在桌面机上观察接口的状态变化与字节布局。

## GPIO 的引脚状态

先看引脚导出前后读到的方向，再切为输出并翻转电平。第三课观察输入引脚的上拉和下拉。程序在 `finally` 中解除导出。

- [观察模拟引脚的导出和释放](01_export_and_release_a_simulated_pin.xl)
- [翻转模拟输出并读回电平](02_toggle_an_output_and_read_back.xl)
- [比较输入引脚的上下拉](03_compare_input_pull_settings.xl)

当前发行包的 `write` 和 `isExported` 在 xlang 中声明为布尔结果，原生实现返回整数。直接使用会在 JIT 或独立构建阶段报类型冲突。本路线使用已通过验收的方向、翻转和读取接口。

## libusb 的设备记录与控制请求

先按索引读一条模拟记录，再用 VID 和 PID 查找。最后生成八字节 GET_DESCRIPTOR 设置报文，核对描述符类型、索引和请求长度。该课只在内存中构造报文字节。 [USB 2.0 规范](https://usb.org/document-library/usb-20-specification)

- [读取一个模拟 USB 设备的标识和位置](../libusb/01_read_one_simulated_device_record.xl)
- [处理 USB 设备查找未命中](../libusb/02_handle_a_device_lookup_miss.xl)
- [编码 USB 设备描述符请求](../libusb/03_encode_a_device_descriptor_request.xl)

在 Windows 发行目录中运行一课，例如：

```powershell
.\xl.exe run examples/learn/extlibs/gpio/01_export_and_release_a_simulated_pin.xl
```
