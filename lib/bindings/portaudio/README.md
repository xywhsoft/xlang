# portaudio 2.1.0

使用 [PortAudio 19.7.0](https://github.com/PortAudio/portaudio/releases/tag/v19.7.0) 查询设备，操作阻塞音频流和回调输出队列。Windows x64 动态库内置 MME 与 WASAPI 后端。音频采用小端有符号 PCM16，按帧交错排列。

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

## 需要避免阻塞写入时

通过 `Audio.openQueuedOutput(device=-1, rate=0, channels=2, block=512, capacity=8192)` 打开 `QueuedOutput`。下例先填入 1024 帧静音，再启动设备，最后等待队列播放完毕。见[完整范例](examples/queued.xl)。

```xl
import portaudio

auto audio = portaudio.Audio()
auto output = audio.openQueuedOutput()
audio.close()
try
    bytes pcm = string.bytes(string.repeat("\0", 4096))
    assert output.tryWrite(pcm)
    output.start()
    assert output.drain(10000)
finally
    output.close()
end
```

- `block` 是每次请求的帧数，`capacity` 是队列总帧数，至少能容纳一个块。队列按交错 PCM16 分配，最多 8 MiB。`capacity()`、`channels()`、`rate()` 返回创建时的参数。
- 使用一个应用线程按顺序操作队列。可以在 `start()` 前预填。`tryWrite(pcm)` 立即复制整个块，空间不足返回 false 且不写入任何帧。空数据、不完整的帧、单次超过总容量的块会抛出 ValueError。`queued()` 和 `available()` 返回当前已排队和可再写入的帧数，运行时每次查询的结果都可能变化。
- 原生[音频回调](https://www.portaudio.com/docs/v19-doxydocs/writing_a_callback.html)从预分配的环形缓冲区取帧，缺少数据时补零。回调中不分配内存、不加互斥锁，也不调用 xlang。`consumed()` 统计已交给设备回调的有效帧，`silenceFrames()` 统计欠载时补的零帧。两者均从打开起累计，不代表扬声器的实际播放位置。
- `drain(timeoutMs=5000)` 等待队列清空，超时返回 false，流保持运行，可重试。清空后调用 PortAudio 正常停止并返回 true。超时仅针对等待队列，驱动还需时间播放已接收的缓冲。避免在界面线程等待。尚未启动却有排队帧时调用会抛出 RuntimeError。
- `active()` 查询流状态。`abort()` 中止并丢弃队列，可重新填充和启动。`close()` 释放设备，不保证播放未完成的帧。需要完整播放时先执行 `drain()`。

## 验证

使用 Python 3.12 以上、CMake、MinGW GCC 和 G++，在仓库根目录运行。

```powershell
python -B tools/core_package_store.py --store D:/xlang-dev-materials/core-extlibs/packages --check portaudio --fetch
```

验证器校验上游源码与许可，解包后执行静态检查、JIT 和 AOT，并在独立目录重复构建。测试需要可用的默认立体声输出设备。它会写入全零 PCM，核对帧数与流时钟、停止、重启、中止、生命周期和错误处理。如果存在兼容的 WASAPI 输出，还会单独验证该后端。测试不调整系统音量，不打开输入设备。

该命令结束后会自动清理验证目录。打开命令最后打印的 JSON，将 `retainedArchive` 对应的成品 ZIP 解压到目标位置，再将 `XLANG_PACKAGE_PATH` 指向解压后的 `extlibs`。AOT 部署需将动态库放在程序旁。另用 4096 轮顺序测试和 100003 帧双线程测试检查队列的样本顺序、回绕、容量和补零。设备回调只传静音。Linux、实际输入、全双工和输入回调待验证或开发。
