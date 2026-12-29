# taglib 2.1.0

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

## 从字节串编辑

```xl
import taglib

bytes source = file.readBytes("录音.flac")
auto tags = taglib.File(source)
tags.set("title", "内存副本")
bytes updated = tags.saveBytes()
auto check = taglib.File(updated)
assert check.get("title") == "内存副本"
check.close()
```

[可运行示例](examples/memory.xl)只读取文件，将编辑后的字节串留在内存。也可以传入网络收到的完整音频或 libsndfile 内存写入器返回的结果。

- `File(audio)` 接收完整的非空 bytes，按内容识别容器。输入上限 512 MiB，内部保留独立副本。写入时还要为编辑副本、封面和返回值预留内存。大文件建议使用路径接口。
- 内存和路径方式共用相同的文本字段、封面和音频属性接口。内存方式调用 `saveBytes()`，回读核对后返回包含音频和标签的完整文件，并关闭快照。不做转码。没有编辑时原样返回。
- 内存对象调用 `save()`、`saveAs()` 或路径对象调用 `saveBytes()` 会抛出 ValueError。保存失败可更正属性后重试。内存快照不会创建临时文件，也不会改变调用方的输入。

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
python -B tools/core_package_store.py --store D:/xlang-dev-materials/core-extlibs/packages --check taglib --fetch
```

已安装匹配版本的可信静态 SDK 时，可用 `--sdk` 传入形如 `taglib-cache/<24 位缓存键>` 的安装目录。工具核对其中的 checksums.json，编译器、版本和配置匹配时才会复用。检查结束时会清理验证目录，成品 ZIP 路径见输出 JSON 的 retainedArchive。解包后将 `XLANG_PACKAGE_PATH` 指向解包的 `extlibs`，可运行 `xl run lib/bindings/taglib/examples/inspect.xl -- sample.mp3`。AOT 程序需要随附 native 目录中的动态库。TagLib 与 utf8cpp 许可文件见包内 COPYING.LGPL、COPYING.MPL、utfcpp-LICENSE，源码版本与哈希见 tools/build_taglib.py。Mutagen 和 FFmpeg 只用于验证。

文件和内存两种方式均用 Mutagen 核对标签，用 FFmpeg 逐份比较解码后 PCM 的哈希。验证范围为 MP3、FLAC、Ogg Vorbis、Ogg Opus 和 M4A 的标签读写、FLAC 多值艺术家及 MP3、FLAC 封面。不同容器对字段名、数值范围、多值和封面类型有不同限制。未映射到通用属性的私有帧和容器结构不保证逐字节保留，珍贵文件请先另存并核对。本构建关闭 zlib，未覆盖压缩 ID3v2 帧和 Linux 实机。
