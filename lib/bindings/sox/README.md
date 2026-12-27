# sox 2.0.0

使用本机 [SoX](https://sourceforge.net/projects/sox/files/sox/14.4.2/) 进行解码、重采样、声道转换、增益、归一化、裁剪、反转、补静音和滤波。使用 `process.cmd` 和独立参数，通过标准输入和输出传递二进制音频。整个效果链只启动一个 SoX 子进程。

## 示例

```xl
import sox

func main(...) as int
    auto audio = sox.load("原声.wav", "wav", 48000, 2)
    auto fx = sox.Effects()
    fx.trim(0, 48000)
    fx.channels(1)
    fx.resample(16000)
    fx.normalize(-3.0)
    auto output = fx.apply(audio)
    output.saveWav("单声道.wav")
    return 0
end
```

[命令行范例](examples/mix.xl)接受输入和输出两个 WAV 路径。它将输入转换成 8 kHz 立体声，再混合为单声道并把振幅减半。

## 接口约定

- 运行时需要 PATH 中的 `sox`。也可以向 `load`、`decode` 和 `Effects` 传入 `executable` 参数，指向可信的可执行文件。扩展包不附带 SoX 程序。使用可信音频。验证环境为 Windows x64 上的 SoX 14.4.2 Windows 32 位命令行版。
- `load(path, format, rate, channels)` 和 `decode(data, format, rate, channels)` 接收文件或内存数据，明确指定输出采样率及声道数。输入格式可选 wav、aiff、au、flac 和 ogg，具体依赖本地 SoX 解码器。已验证前四种。
- `Audio(pcm, rate, channels)` 接收小端有符号 16 位交错样本。采样率为 1000 到 384000 Hz，声道数为 1 到 8。用 `frames()`、`rate()`、`channels()` 和 `pcm()` 获取元数据与原始字节。用 `wav()` 导出含正确长度的 RIFF/WAVE，或用 `saveWav(filename)` 原子写入文件。
- `Effects` 按添加顺序执行。调用 `trim(start, frames)` 或 `pad(before, after)` 时单位为执行到该步骤时的采样帧。一帧包含所有声道各一个样本。例如 48 kHz 立体声的 1 秒对应 48000 帧。
- `gain(db)` 单位为分贝，`normalize(peakDb=-1)` 设置峰值。还可调用 `reverse()`、`resample(rate)`、`channels(count)`、`lowpass(hz)` 和 `highpass(hz)`。截止频率应低于当前采样率的一半。详见 [SoX 效果说明](https://manpages.debian.org/bookworm/sox/sox.1.en.html)。`apply(audio)` 返回新对象，可对多份输入重用同一条链。
- 单次输入、输出各限 64 MiB，子进程限时 60 秒。输入格式或参数错误抛出 `ValueError`，子进程失败、超时或输出截断抛出 `RuntimeError`。原有 5 个辅助函数保留。效果名称表覆盖的名称多于当前提供的方法。

## 复验

在仓库根目录使用 Python 3.12 以上执行。

```powershell
python -B tools/check_sox_extlib.py --work D:/xlang-dev-materials/core-extlibs --fetch --verify-rebuild
```

验证器仅在外部目录使用经校验的 Windows 工具包，已缓存时可省略 `--fetch`。解包后执行静态检查、JIT 和 AOT。以确定性样本逐帧核对四种输入格式、混音增益、反转、裁剪和补静音。用恒定值检查重采样、滤波和峰值归一化。独立读回 WAV 文件，核对两种执行方式的结果并重复构建扩展归档。验证过程不接触音频设备。
