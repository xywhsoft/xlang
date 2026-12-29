# libsndfile 2.1.0

使用 [libsndfile 1.2.2](https://github.com/libsndfile/libsndfile/releases/tag/1.2.2) 分块读写音频文件。支持按帧定位、查询采样参数、读写常用标签，以及交错 PCM16LE 与浮点采样之间的转换。

## 复制一段音频

以下代码读取第一秒，按原采样率、声道数写成 16 位 FLAC。每次最多读 4096 帧。目标已有内容时，写入成功会覆盖它。

```xlang
import libsndfile

auto input = libsndfile.Reader("input.wav")
auto output = libsndfile.Writer("excerpt.flac", input.rate(), input.channels())
try
    int remaining = input.rate()
    while remaining > 0
        int request = remaining
        if request > 4096 then request = 4096 end
        bytes pcm = input.readPcm16(request)
        if pcm.length == 0 then break end
        remaining -= output.writePcm16(pcm)
    end
    output.close()
finally
    output.abort()
    input.close()
end
```

一帧包含每声道各一个采样。立体声的顺序是左、右、左、右。1 帧立体声 PCM16LE 占 4 字节。若需保留 24 位 PCM 或浮点精度，用 `readSamples` 和 `writeSamples`，并显式选择目标编码。库不会自动重采样或混音。

## 在内存中读写

从网络或资源包得到完整文件时可直接传入字节串。下面将五个采样帧写成 FLAC，再从内存解码。见[可运行示例](examples/memory.xl)。

```xlang
import libsndfile

bytes pcm = b"\x00\x80\x00\xc0\x00\x00\x00\x40\xff\x7f"
auto output = libsndfile.Writer(16000, 1, "flac")
assert output.writePcm16(pcm) == 5
bytes encoded = output.finish()
auto input = libsndfile.Reader(encoded)
assert input.readPcm16(5) == pcm
input.close()
```

- `Reader(data, rawRate = 0, rawChannels = 0, rawEncoding = "")` 接受非空 bytes。按内容识别有头文件。无头数据需指定采样率和声道数，如 `Reader(pcm, 16000, 1, "PCM_16")`。打开时复制输入，后续可分块读取和按帧定位。
- `Writer(rate, channels, container, encoding = "", maxBytes = 67108864)` 用容器名指定目标。可设置标签并分多次写入。成功后调用 **`finish()`**，它会刷新编码器、补齐头部、返回完整文件的 bytes 并释放写入器。取消用 `abort()`。文件写入器仍用 `close()` 保存。用错结束方法抛出 ValueError，仍可改用正确方法。
- 内存输入上限为 512 MiB，内存输出默认限 64 MiB，可选 1 字节至 512 MiB，按需分配。限制针对编码文件长度，另需解码缓冲区和返回值副本所占的内存。超过容量可能在打开、写入或最后刷新时报 RuntimeError，不返回半个文件。较大的文件适合用路径接口分块读写。
- 这里使用 [libsndfile 的虚拟文件接口](https://libsndfile.github.io/libsndfile/api.html#open_virtual)，需要完整可定位的数据。处理实时原始 Opus 包可使用 opus 扩展。

## 读取

- `Reader(filename)` 按文件内容识别格式。无头 PCM 文件可用 `Reader(filename, 16000, 1, "PCM_16")` 指定采样率、声道数和编码。
- `rate()`、`channels()`、`frames()` 分别返回采样率、声道数和文件报告的总帧数。`container()`、`encoding()` 返回上游格式名。`nativeFormat()` 返回真实的组合格式码。
- `readPcm16(frames)` 返回小端有符号 PCM16 字节串，浮点源超出量程的值会被限幅。`readSamples(frames)` 返回交错的浮点数组，整数源归一化，浮点源保留幅度。两种读取都可能在末尾返回较短的数据，到达末尾后返回空结果。不要用总帧数推断一次实际读到了多少数据。
- `tell()` 返回下一次读取的起始帧。`seekable()` 确认文件能否定位。`seek(offset, mode = 0)` 按帧移动并返回新位置，模式 0、1、2 分别以开头、当前位置、结尾为基准。超出文件范围会抛出异常。
- `tag("title")` 获取标签，缺失返回空串。标签名支持 title、copyright、software、artist、comment、date、album、license、tracknumber 和 genre。具体支持范围由容器决定。

## 写入

`Writer(filename, rate, channels, encoding = "", container = "")` 按扩展名选择容器，也可显式指定。常用组合如下。

| 扩展名 | 默认编码 | 可选编码示例 |
| --- | --- | --- |
| wav、aiff、au、caf | PCM_16 | PCM_24、PCM_32、FLOAT、DOUBLE |
| flac | PCM_16 | PCM_24 |
| ogg、oga | VORBIS | OPUS |
| opus | OPUS | |
| mp3 | MPEG_LAYER_III | |

用 `isSupported(container, encoding, rate, channels)` 预检当前库的格式组合，空编码表示默认。文件能否实际创建还取决于路径与编码器参数。

- `setTag(key, value)` 在第一次写入前调用。`writePcm16(pcm)` 和 `writeSamples(values)` 要求输入是完整且非空的帧，返回写入帧数。`frames()` 返回已写入的帧总数。浮点输入必须有限。整数及压缩目标接收 -1 到 1 的归一化样本。FLOAT 和 DOUBLE 可保留超出单位范围的有限幅度。
- **成功时显式调用 `close()`**，完成文件头后将同目录临时文件替换到目标位置。取消时调用 `abort()`。未关闭就销毁对象也会丢弃临时文件。两者均可重复调用。同一实例按顺序使用。
- 双声道 MP3 写入通过 libsndfile 的 32 位整数路径传递 PCM16 全部有效位，避免 1.2.2 的交错短整数写入路径丢失部分采样。对 Ogg Opus 等有容器的文件使用本包。需要按包处理网络流时可使用 opus 扩展。

## 兼容性与验证

旧的 `formatMajor`、`formatSubtype`、`formatFromExt`、`seekMode` 和 `errorName` 继续按 1.0.0 表查询。历史表与上游常量存在冲突，例如原 `formatFromExt("flac")` 返回 0x150000，上游 FLAC 的容器码为 0x170000。新代码请用名称选择格式，读取时用 `container()` 和 `encoding()` 获取名称。

在仓库根目录使用 Python 3.10+、GCC 和本机 x64 的 xlang 运行目录执行。

```powershell
python -B tools/check_libsndfile_extlib.py --work D:/xlang-dev-materials/core-extlibs --fetch --verify-rebuild
```

Windows 使用上游发布的独立动态库，候选包带有 COPYING。部署独立程序时将 `native/sndfile.dll` 和 `native/xlang_libsndfile.dll` 一起放到 EXE 旁。JIT 试用时将脚本输出的包目录的父目录 `extlibs` 设为当前终端的 `XLANG_PACKAGE_PATH`，运行[自带数据的定位示例](examples/blocks.xl)。Linux 路径需要同版本的系统开发包和 FFmpeg，尚待实机验证。

验证端使用 Python wave 和独立 FFmpeg 程序。FFmpeg 仅用于测试，留在外部目录。WAV、FLAC、AIFF、AU 和 CAF 双向转码核对完整 PCM，Ogg Vorbis、Ogg Opus 和 MP3 逐声道核对信噪比。另测中文路径、采样边界、标签、定位、异常输入、取消写入和覆盖保存。文件与内存两种方式分别读写同一组 8 种格式，比较解码后的 PCM。测试还覆盖内存输入副本、标记、原始数据、输出刚好放得下和最后刷新时少 1 字节的情况。
