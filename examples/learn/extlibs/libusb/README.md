# 用 libusb 读取设备清单

使用 xlang 0.6.2 和 Windows x64 或 Linux x64 发行目录中的 `libusb` 2.0.0（ABI 1）。短课都可以在没有可见设备时运行。枚举结果受宿主、驱动和设备可见性影响。在虚拟机或 WSL 中可能得到空列表。

## 枚举和筛选

1. [枚举宿主可见的 USB 设备](01_enumerate_visible_usb_devices.xl)
2. [读取产品标识、设备类别和总线位置](02_read_ids_class_and_bus_location.xl)
3. [在同一份快照中查找 VID/PID](03_handle_a_snapshot_lookup_miss.xl)

第一课加 `-- --show` 可观察实际数量，第二课用同一参数查看每条记录。VID 和 PID 是厂商和产品标识，同型号的多台设备可能共享一组值。总线号和地址描述枚举时的位置，重新插拔后地址可能改变。 [libusb 设备枚举接口](https://libusb.sourceforge.io/api-1.0/group__libusb__dev.html)

## 快照、上下文和状态

4. [关闭上下文后继续读取快照](04_keep_device_records_after_close.xl)
5. [在打开设备前校验 VID/PID](05_validate_ids_before_opening.xl)
6. [为下一次枚举创建新上下文](06_recreate_a_closed_context.xl)
7. [从状态码读出原生错误名称](07_read_native_error_names.xl)
8. [按总线汇总设备](08_group_visible_devices_by_bus.xl)

原版 `examples/extlibs/system/libusb.xl` 与 `extlibs/libusb/examples/devices.xl` 都枚举真实宿主，并核对描述符范围，对应第 1、2 课。这组短课覆盖可在任意设备清单上运行的部分。实际传输需要目标设备、驱动或权限，以及已知的接口号、端点和设备协议。用 `Context.open` 打开设备后，在 `finally` 中释放已声明的接口和设备；处理 `Transfer.status` 时也要检查 `transferred`，超时可能伴随部分数据。 [libusb 同步传输接口](https://libusb.sourceforge.io/api-1.0/group__libusb__syncio.html)
