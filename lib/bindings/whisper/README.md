# whisper 2.0.0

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
- `transcribeFile(filename)` 和 `transcribe(wav)` 分别读取文件或内存中的 RIFF/WAVE。支持 16 kHz、单声道、有符号 16 位小端 PCM。允许有 LIST 等辅助块。`transcribePCM(data)` 直接接收相同规格的原始音频字节。每次处理 0.1 秒至 15 分钟，WAV 文件最多 32 MiB。其他采样率、声道数或压缩格式需先转换。
- 三种方法的可选参数均为 `lang="auto"`、`threads=2`、`translate=false`。线程数为 1 到 32。英文专用模型仅接受 auto 和 en，不提供翻译。多语模型可通过 `multilingual()` 识别，语言检测和转译英语仍待真实多语样本复验。
- 结果含 `language`、`text`、`segments` 和 `srt()`。每个段落含 `startMs`、`endMs` 和 `text`。时间以输入起点为零，限制在音频时长内。SRT 序号从 1 开始，忽略空白和零时长段。
- 使用贪心解码，每次转写独立。可以串行复用同一个模型，新的调用和模型关闭不会清空以前的结果。不要并发使用同一实例。模型和音频参数错误抛出 `ValueError`，关闭后访问抛出 `RuntimeError`。重复 `close()` 安全。
- 保留 6 个旧辅助函数。时间格式为 HH:MM:SS.mmm，拒绝负值。英文专用模型名称也可以查到参数量。

## 构建和验证

需要 Python 3.12 以上、CMake、GCC 和 G++。在仓库根目录执行。

```powershell
python -B tools/check_whisper_extlib.py --work D:/xlang-dev-materials/core-extlibs --fetch --verify-rebuild
```

工具按 SHA-256 校验上游源码、测试模型及上游 11 秒英文语音样本。解包后运行静态检查、JIT 和 AOT。核对全部单词、分段顺序、SRT 格式、WAV 和 PCM 的一致性，还会检查模型截断、错误音频和生命周期。最后独立构建第二份归档并比较字节。

模型和输入样本留在外部工作目录，不进入扩展包或 Git。缓存完整后可省略 `--fetch`。试用时把 `XLANG_PACKAGE_PATH` 指向本批次的 `unpacked/extlibs`。部署 AOT 可执行文件时将包内动态库放在程序旁。
