# portaudio 2.0.0

使用 [PortAudio 19.7.0](https://github.com/PortAudio/portaudio/releases/tag/v19.7.0) 查询设备和操作阻塞音频流。Windows x64 动态库内置 MME 与 WASAPI 后端。音频采用小端有符号 PCM16，按帧交错排列。

## 设备与输出

```xl
import portaudio

func main(...) as int
    auto audio = portaudio.Audio()
    try
        for device in audio.devices()
            println(device.name + " " + string(device.defaultRate))
        end
    finally
        audio.close()
    end
    return 0
end
```

[范例](examples/devices.xl) 默认列出设备。传入 `--silent` 可在默认立体声输出端点写入 4096 帧静音。

- `Audio.count()` 返回设备数，`device(id)` 和 `devices()` 返回设备快照。字段为 `id`、`name`、`api`、`inputChannels`、`outputChannels` 和 `defaultRate`。通道数表示设备提供的最大值。`defaultOutput()` 和 `defaultInput()` 返回当前默认索引，无对应设备时为 -1。
- `supports(id, rate, channels, input=false)` 通过设备驱动查询 PCM16 支持情况。`validRate(rate)` 沿用旧的常见采样率列表。实际可用格式以驱动为准。
- `openOutput(device=-1, rate=0, channels=2, block=512)` 打开停止状态的输出流。-1 表示默认设备，0 Hz 表示使用设备默认采样率。`openInput` 参数相同，默认单声道。输入需要系统授权及可用的输入设备，本轮没有采集麦克风或验证真实输入。
- 使用前调用 `start()`。`write(pcm)` 接收无文件头的 PCM16 字节，返回已提交的完整帧数。`read(frames)` 从输入流读取指定帧数并返回字节。每帧字节数为通道数乘 2。单次最多 8 MiB。读写都可能等待设备，请勿阻塞界面线程。
- `channels()`、`rate()`、`active()`、`available()`、`time()`、`latency()` 返回通道数、采样率、运行状态、可用帧数、流时钟和延迟。时间单位为秒。`interruptions()` 统计驱动报告的输入溢出或输出欠载次数。
- `stop()` 等待已提交的输出播放完毕，`abort()` 立即中止。两者之后均可再次启动。使用 `finally` 关闭资源，正常播放应先 `stop()` 再 `close()`。已打开的流可在 Audio 关闭后继续使用，建议在同一线程串行操作。同一对象重复关闭安全。
- 保留 7 个旧函数。1.0 的 `errorName` 使用原有演示编号，其中部分编号与 PortAudio 不同。真实状态码应使用 [Pa_GetErrorText](https://www.portaudio.com/docs/v19-doxydocs/portaudio_8h.html) 对应的 `errorText(code)`。无效参数抛出 `ValueError`，设备和流操作失败抛出 `RuntimeError`。

## 验证

使用 Python 3.12 以上、CMake、MinGW GCC 和 G++，在仓库根目录运行。

```powershell
python -B tools/check_portaudio_extlib.py --work D:/xlang-dev-materials/core-extlibs --fetch --verify-rebuild
```

验证器校验上游源码与许可，解包后执行静态检查、JIT 和 AOT，并在独立目录重复构建。测试需要可用的默认立体声输出设备。它会写入全零 PCM，核对帧数与流时钟、停止、重启、中止、生命周期和错误处理。如果存在兼容的 WASAPI 输出，还会单独验证该后端。测试不调整系统音量，不打开输入设备。

试用时将 `XLANG_PACKAGE_PATH` 指向构建目录的 `unpacked/extlibs`。AOT 部署需将动态库放在程序旁。Linux、实际输入、全双工和回调流待验证或开发。
