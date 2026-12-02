# XGE 原版几何与音频范例对照

[返回扩展库路线](../README.md#图形与界面)

左列从 Windows 或 Linux 发行目录中的 `examples/xge/` 开始。逐课练习使用同版 XGE 3.0.0，在 CPU 上运行。

## 几何

| 原版脚本 | 逐课入口 | 深入练习 |
| --- | --- | --- |
| `shape_matrix.xl` | [先缩放再平移](06_scale_then_translate.xl) | 观察原版用容差验证二维逆变换的结果。 |
| `shape_svg_path.xl` | [导出并重新导入路径](07_round_trip_svg_path.xl) | 原版将二次贝塞尔路径嵌进 SVG 文档，再读取它的边界。 |

## 音频

| 原版脚本 | 逐课入口 | 深入练习 |
| --- | --- | --- |
| `audio_clip.xl` | [在内存中解码 WAV](03_decode_pcm_wave_in_memory.xl)、[写出文件再读回](04_write_and_read_pcm_wave.xl)、[限制解码大小](05_limit_decoded_audio_size.xl) | 原版读取随发行目录提供的 `data/tone.wav` 并计算峰值，还展示样本视图的生命周期。 |

原版目录还提供播放、设备回退和音频资源加载范例。查看发行目录中 XGE 的索引可了解这些范例的运行条件。
