# XGE 原版音频范例对照

[返回扩展库路线](../README.md#音频数据与格式)

左列从 Windows 或 Linux 发行目录中的 `examples/xge/` 开始。顺序练习从自行生成的音频开始，只需能够运行同版 XGE 3.0.0。

| 原版脚本 | 逐课入口 | 深入练习 |
| --- | --- | --- |
| `audio_clip.xl` | [在内存中解码 WAV](03_decode_pcm_wave_in_memory.xl)、[写出文件再读回](04_write_and_read_pcm_wave.xl)、[限制解码大小](05_limit_decoded_audio_size.xl) | 原版读取随发行目录提供的 `data/tone.wav` 并计算峰值，还展示样本视图的生命周期。 |

原版目录还提供播放、设备回退和音频资源加载范例。查看发行目录中 XGE 的索引可了解这些范例的运行条件。
