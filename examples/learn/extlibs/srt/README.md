# SRT 与 WebVTT 字幕

用固定的字幕文本练习读取、平移、规范化和格式转换。需要 Windows 或 Linux 发布目录中的 SRT 1.0.0（ABI 1）。课例在内存中处理文本，无需媒体文件。[启动命令](../../README.md#开始运行)

## 读写一条 SRT 字幕

1. [读出起止时间与正文](01_read_cue.xl)
2. [保留多行正文及行内空格](03_read_multiple_caption_lines.xl)
3. [用起止毫秒值生成一条字幕](05_build_a_cue_from_milliseconds.xl)
4. [写出时重新编号](04_renumber_cues_when_writing_srt.xl)

## 调整时间并识别无效输入

1. [把两个端点一起延后](02_delay_timestamps.xl)
2. [核对时间戳跨小时的进位](06_format_a_shift_across_an_hour.xl)
3. [处理分钟超出范围的时间戳](07_reject_an_invalid_timestamp.xl)
4. [识别结束时间早于起点的字幕](08_reject_a_reversed_srt_cue.xl)
5. [识别完整字幕之后的零字节](14_reject_an_embedded_zero_byte.xl)

## 转到 WebVTT

1. [读取字幕标识与设置](09_read_webvtt_id_and_settings.xl)
2. [写出完整小时并保留设置](10_normalize_a_short_webvtt_timestamp.xl)
3. [读取带 NOTE 注释的字幕](11_skip_a_webvtt_note_block.xl)
4. [检查时间箭头两侧的空白](13_check_webvtt_arrow_spacing.xl)
5. [往返 SRT 与 WebVTT 并核对正文](12_round_trip_text_between_srt_and_webvtt.xl)

内部端点都用整数毫秒表示。`build` 写 SRT，`buildVtt` 写 WebVTT。两种格式各自能表达的字幕元数据不同，转换课核对时间和正文。WebVTT 设置以文本读出，显示样式由播放器处理。

## 综合练习

- [整条字幕轨延后并导出 WebVTT](15_delay_a_track_and_export_webvtt.xl)
- [按指定时刻查找正在显示的字幕](16_find_the_caption_at_a_time.xl)

原版 `examples/extlibs/data_format/srt.xl` 组合了双语正文、轨道平移和转换。`srt_pair.xl` 核对两种格式及 WebVTT 设置。包内 `extlibs/srt/examples/normalize.xl` 演示如何规范化换行和序号。
