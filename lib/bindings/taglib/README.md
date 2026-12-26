# taglib 2.0.0

读取音频属性、编辑文本标签和封面。候选包使用 TagLib 2.3.2，保留 1.0.0 的 `frameName`、`genreName`、`formatName`、`validIsrc`。旧辅助函数只查表或检查字符格式。

```xl
import taglib

auto song = taglib.File("原曲.flac")
println(song.get("title"))
println(song.durationMs())
song.set("title", "新标题")
song.setValues("artist", ["甲", "乙"])
song.remove("genre")
song.addPicture(file.readBytes("封面.png"), "image/png", "正面")
song.saveAs("副本.flac")
```

## 读写约定

- `File(path)` 读取标签、封面和音频属性快照，随即释放源文件。采样率 `rate()` 单位为 Hz，`channels()` 返回声道数，`durationMs()` 为毫秒，`bitrateKbps()` 为 kb/s。时长与码率由容器和编码决定，可能是估算值。
- `keys()` 列出标准化属性名。文本键不区分 ASCII 大小写。常见键有 `TITLE`、`ARTIST`、`ALBUM`、`GENRE`、`TRACKNUMBER`、`DATE`。`values(key)` 返回全部值，`get(key)` 返回首值。缺失时分别返回空数组和空字符串。
- `set`、`setValues` 替换字段。值须为非空字符串，键不含等号，文本参数不接受 NUL。用 `remove(key)` 删除，返回字段是否存在。
- `pictureCount()` 给出图片数。`picture(index = 0)` 返回独立的 `Picture`，包含 `data`、`mimeType`、`description`、`kind`。`addPicture(data, mimeType, description = "", kind = "Front Cover")` 追加原始图片字节，不做图像解码。`removePicture(index = 0)` 按零基下标删除。封面在内存中保存，处理大文件时应注意内嵌图片大小。
- `close()` 放弃改动，可重复调用。析构也会丢弃未保存的编辑。`save()` 原地替换，`saveAs(target)` 另存为相同扩展名的文件，目标存在时会被覆盖。成功后关闭快照。写入时要为同目录临时副本留出空间。
- 打开失败或保存失败抛出 `RuntimeError`。参数和下标错误抛出 `ValueError`。保存前后检查源文件大小与修改时间，临时副本回读核对文本字段、删除结果、封面、采样率与声道数。保存失败可以修改后重试。检查不能替代并发锁，请避免同时写同一文件。

## 验证与限制

仓库根目录执行以下命令，需 Python 3.12、CMake、C++17 和 Make。Windows 使用 MinGW-w64 的 g++ 和 mingw32-make。Linux 还需带相应编解码器的 FFmpeg。依赖源码、静态库、测试工具、样本和候选归档均写入指定外部目录。

```text
python -B tools/check_taglib_extlib.py --work D:/xlang-dev-materials/core-extlibs --fetch --verify-rebuild
```

解包后将 `XLANG_PACKAGE_PATH` 指向解包的 `extlibs`，可运行 `xl run lib/bindings/taglib/examples/inspect.xl -- sample.mp3`。AOT 程序需要随附 native 目录中的动态库。TagLib 与 utf8cpp 许可文件见包内 COPYING.LGPL、COPYING.MPL、utfcpp-LICENSE，源码版本与哈希见 tools/build_taglib.py。Mutagen 和 FFmpeg 只用于验证。

验证范围为 MP3、FLAC、Ogg Vorbis、Ogg Opus 和 M4A 的标签读写、FLAC 多值艺术家及 MP3、FLAC 封面。不同容器对字段名、数值范围、多值和封面类型有不同限制。未映射到通用属性的私有帧和容器结构不保证逐字节保留，珍贵文件请先另存并核对。本构建关闭 zlib，未覆盖压缩 ID3v2 帧和 Linux 实机。
