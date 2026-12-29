# whisper 2.2.0

使用 [whisper.cpp 1.9.6](https://github.com/ggml-org/whisper.cpp/tree/v1.9.6) 在 CPU 上离线转写语音，返回文字、语言和带毫秒时间戳的分段，可导出 SRT 字幕。程序运行时无需 Python、网络或单独安装 whisper.cpp。模型文件由调用方提供。

## 使用

```xl
import whisper

func main(...) as int
    auto recognizer = whisper.load("ggml-tiny.en-q5_1.bin")
    try
        auto result = recognizer.transcribeFile("语音.wav")
        println(result.text)
        assert file.writeBytesAtomic("字幕.srt", encoding.encodeUtf8(result.srt()))
    finally
        recognizer.close()
    end
    return 0
end
```

[命令行范例](examples/transcribe.xl) 接收模型和 WAV 文件的路径，每行显示起始时间和文字。

## 输入与结果

- `load(filename)` 从文件读取权重，`Model(data)` 接受模型字节。使用可信来源的 [whisper.cpp GGML 模型](https://huggingface.co/ggerganov/whisper.cpp)。当前限制 1 GiB，检查模型头、词表范围、张量记录、重复名称和数据长度。已实际验证 tiny.en 的 Q5_1 版本。没有权重的测试模型和截断记录会被拒绝。
- `transcribeFile(filename)` 和 `transcribe(wav)` 分别读取文件或内存中的 RIFF/WAVE。支持单声道或双声道、有符号 16 位小端 PCM，允许有 LIST 等辅助块。WAV 头中的采样率、声道数、帧长度和每秒字节数必须一致。
- `transcribePCM(data, lang="auto", threads=2, translate=false, sampleRate=16000, channels=1)` 接收无文件头的 PCM16。双声道按左、右交错排列。例如 `model.transcribePCM(recording, sampleRate=48000, channels=2)` 可转写 48 kHz 立体声录音。
- 采样率可为 8000、11025、12000、16000、22050、24000、32000、44100、48000、88200 或 96000 Hz。双声道按帧取均值，左右声道反相可能抵消语音。16 kHz 直接送入模型，其余采样率通过加窗 sinc 滤波转换到 16 kHz，避免降采样时高频混叠。
- 每次处理 0.1 秒至 15 分钟，输入最多 32 MiB，两个限制同时生效。48 kHz 双声道 PCM16 一次约可处理 174 秒。不支持压缩编码、浮点 WAV、WAVE_FORMAT_EXTENSIBLE 或多于两个声道。
- 三种转写方法共有的可选参数为 `lang="auto"`、`threads=2`、`translate=false`。线程数为 1 到 32。英文专用模型仅接受 auto 和 en，不提供翻译。多语模型可通过 `multilingual()` 识别，语言检测和转译英语仍待真实多语样本复验。
- 结果含 `language`、`text`、`segments` 和 `srt()`。每个段落含 `startMs`、`endMs` 和 `text`。时间以输入起点为零，限制在音频时长内。SRT 序号从 1 开始，忽略空白和零时长段。
- 使用贪心解码，每次转写独立。可以串行复用同一个模型，新的调用和模型关闭不会清空以前的结果。不要并发使用同一实例。模型和音频参数错误抛出 `ValueError`，关闭后访问抛出 `RuntimeError`。重复 `close()` 安全。
- 保留 6 个旧辅助函数。时间格式为 HH:MM:SS.mmm，拒绝负值。英文专用模型名称也可以查到参数量。

## 长录音

裸 PCM16LE 文件可以分块转写，输入大小不再受单次解码的 32 MiB 限制。录音机和解码器输出时要保留采样率和声道数。裸文件中没有这些信息，传错参数可能导致语速或音调错误。不要将带文件头的 WAV 或压缩数据当作裸 PCM 传入。

```xl
import whisper

auto model = whisper.load("ggml-tiny.en-q5_1.bin")
try
    auto result = model.transcribePCMFile("录音.pcm",sampleRate=48000,channels=2,blockSeconds=60)
    assert file.writeBytesAtomic("录音.srt",encoding.encodeUtf8(result.srt()))
finally
    model.close()
end
```

`transcribePCMFile(filename, lang="auto", threads=2, translate=false, sampleRate=16000, channels=1, blockSeconds=30)` 顺序解码整个文件。每块最多 32 MiB，目标时长为 1 至 900 个整秒。最后一块不足 100 毫秒时，重新平分最后两块的音频帧。自动语言检测取第一块的结果。每块独立识别，无上下文和重叠，连续说话时可能切断词句。返回的 `Transcript` 保留所有文字和分段，非空块的文字间加一个空格，字幕时间相对文件起点。内存使用还包括模型、解码工作区及累计的转写结果。

只需要一块一块处理时，可单独使用 `whisper.PCMReader(filename, sampleRate=16000, channels=1, blockSeconds=30)`。在 `read()` 前取 `positionMs()` 可得到本块起始毫秒数。返回空字节串表示已读完。用 `finally` 关闭读取器。要求文件内容保持不变，检测到读取中截短或末尾长度变化时会抛出 `IOError`。长度检查不能发现同长度的内容替换。

[读取测试](test/blocks.xl)覆盖最短输入、声道对齐和短尾块。[长录音测试](test/long_audio.xl)将两段相同的 11 秒英语样本写成一份裸 PCM，逐段比较第二段的识别结果与时间偏移。这项测试检查分块和字幕衔接，不能推断连续长对话的识别准确率。

## 构建和验证

需要 Python 3.12 以上、CMake、GCC 和 G++。在仓库根目录执行。

```powershell
python -B tools/core_package_store.py --store D:/xlang-dev-materials/core-extlibs/packages --check whisper --fetch
```

工具按 SHA-256 校验上游源码、测试模型及上游 11 秒英文语音样本。解包后运行静态检查、JIT 和 AOT。分别用原始 16 kHz 单声道和派生的 48 kHz 双声道录音核对全部单词、分段顺序、SRT 格式、WAV 和 PCM 的一致性。另用 11 种采样率的合成信号检查时长、幅度、相位和高频抑制，还会检查模型截断、错误音频和生命周期。同一模型会连续转写 WAV 和裸 PCM，分别核对单声道和双声道的结果。验证器为每次 JIT 或独立程序运行预留最多 900 秒。最后独立构建第二份归档并比较字节。

模型和输入样本不进入扩展包或 Git。已有缓存时可用两次 `--input` 指定 `whisper-1.9.6.tar.gz`、`ggml-tiny.en-q5_1.bin` 的完整路径，替换 `--fetch`。验证结束后自动回收工作目录，保留候选包和验证记录。部署 AOT 可执行文件时将包内动态库放在程序旁。
