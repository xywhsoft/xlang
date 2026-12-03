# XGE 音频

需要 xlang 0.6.2，以及 Windows 或 Linux 发行目录中的 XGE 3.0.0（ABI 2）和同版原生依赖。运行播放课前，准备桌面图形后端、可用的音频输出和可写的临时目录。播放课用程序生成的静音样本观察状态。 [启动命令](../../../README.md#开始运行)

## 解码与检查样本

先[从内存解码 WAV](../03_decode_pcm_wave_in_memory.xl)、[写入文件再读回](../04_write_and_read_pcm_wave.xl)，再[限制解码占用的字节数](../05_limit_decoded_audio_size.xl)。本章前三节也可以在无窗口、无音频设备的环境运行。

1. [关闭片段后读取仍持有的 PCM 样本](01_keep_pcm_samples_after_closing_the_clip.xl)
2. [按帧找到两个声道各自的峰值](02_measure_stereo_peaks_by_frame.xl)
3. [通过解码回调响应取消请求](03_cancel_pcm_decoding_from_a_callback.xl)

双声道样本按左、右交错存放。第二课用同一帧的两个索引分别计算峰值。第三课在回调返回非零时取消，当前发行包报告 `XGE_ERROR_INVALID_STATE`。

## 音频引擎、音效与流

4. [核对音频引擎初始化前后的状态](04_start_and_stop_the_audio_engine.xl)
5. [读回循环音效的播放、暂停、恢复与停止状态](05_pause_resume_and_stop_a_looped_sound.xl)
6. [分别设置和读取总音量及音频组音量](06_read_group_volume_separately_from_master_volume.xl)
7. [在加载请求关闭后播放已接管的音效](07_take_a_sound_before_closing_its_load_request.xl)
8. [缺少可选音效时使用回退资源](08_play_a_fallback_when_an_optional_sound_is_missing.xl)
9. [打开 WAV 流并观察播放状态](09_stream_a_wave_until_playback_is_stopped.xl)

在主线程关闭音效、流、组和加载请求，再关闭音频引擎。加载课在 `start` 前登记回调，读取就绪状态后用 `take` 接管音效。流式播放课把 WAV 保留到流关闭。

需要听到实际音效时，可以继续阅读使用发行 WAV 资源的原版播放范例。 [原版音频范例对照](../legacy-topics.md#音频)
