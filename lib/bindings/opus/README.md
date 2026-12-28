# opus 2.1.0

使用 [libopus 1.5.2](https://github.com/xiph/opus/tree/v1.5.2) 的通用浮点实现，在有符号 PCM16LE 音频帧和原始 Opus 包之间转换。可处理单声道或双声道连续流，检查包的时长和带宽，发生丢包时可做补偿或带内前向纠错。接口不读写 Ogg 容器、WAV 文件头或 RTP 包头。

## 从一个音频帧开始

每条流分别创建编码器和解码器，按播放顺序逐帧调用并保留状态。立体声 PCM 按左、右声道交错排列。应用模式可用 2048（语音）、2049（普通音频，默认）或 2051（受限低延迟）。

```xlang
import opus

auto encoder = opus.Encoder(16000, 1, 2048)
auto decoder = opus.Decoder(16000, 1)
encoder.setBitrate(24000)
encoder.setVbr(false)
bytes pcm = string.bytes(string.repeat("\0", 640))
bytes packet = encoder.encode(pcm)
assert opus.packetSamples(packet, 16000) == 320
assert decoder.decode(packet).length == 640
encoder.close()
decoder.close()
```

[可运行示例](examples/roundtrip.xl)使用 16 kHz 单声道的 20 ms 静音帧。替换为实际 PCM 时，每帧字节数等于每声道采样数乘以声道数再乘以 2。编码输入支持 2.5、5、10、20、40、60 ms。下面的采样数均按每个声道计算。

| 采样率 | 2.5 ms | 10 ms | 20 ms | 60 ms |
| --- | --- | --- | --- | --- |
| 8000 | 20 | 80 | 160 | 480 |
| 12000 | 30 | 120 | 240 | 720 |
| 16000 | 40 | 160 | 320 | 960 |
| 24000 | 60 | 240 | 480 | 1440 |
| 48000 | 120 | 480 | 960 | 2880 |

## 编码与解码

- `Encoder(rate, channels, application = 2049)` 的 `encode(pcm)` 返回一个独立的包。自行存储或传输时需要保留每个包的边界。编码器的 `lookahead()` 给出算法延迟，做离线拼接时需补足尾部输入、去掉开头延迟并按原长度裁剪。Opus 有损压缩不能保证 PCM 数值逐点还原。
- `setBitrate(bitsPerSecond)` 设置流的总目标码率，`bitrate()` 查询当前值。`setComplexity(0..10)` 调整复杂度，`setVbr(enabled)` 控制可变码率，`setDtx(enabled)` 控制静音期间的非连续发送。
- `Decoder(rate, channels)` 的 `decode(packet)` 返回 PCM16LE 字节串。输入应为单个完整包，最长 120 ms。空包、结构错误和错误帧长抛出 ValueError。协议层应另做传输完整性检查。
- `packetSamples(packet, rate = 48000)` 给出按指定输出采样率计算的时长，`packetChannels(packet)` 给出编码声道数，`packetFrames(packet)` 返回内部帧数。`bandwidth(packetBandwidth(packet))` 可查看带宽名称。
- `reset()` 清空流历史，`finalRange()` 查询最近一次编解码状态，`close()` 可重复调用。已返回的字节串可独立保留。每个实例按顺序使用。

## 调整传输包的时长

已编码的单流帧可直接合并或拆开，省去解码和重新编码。下面把三个 20 ms 的单声道包合并为一个 512 字节的包，再读取末尾一帧。完整范例见 [repacketize.xl](examples/repacketize.xl)。

```xlang
import opus

auto encoder = opus.Encoder(48000, 1, 2051)
encoder.setBitrate(64000)
encoder.setVbr(false)
bytes pcm = string.bytes(string.repeat("\0", 1920))
auto batch = opus.Repacketizer()
batch.add(encoder.encode(pcm))
batch.add(encoder.encode(pcm))
batch.add(encoder.encode(pcm))
bytes wire = batch.packet(512)
assert opus.packetSamples(wire) == 2880
batch.reset()
batch.add(wire)
bytes last = batch.frameRange(2, 1)
assert opus.packetSamples(last) == 960
batch.close()
encoder.close()
```

- `add(packet)` 复制一整个包，保留帧顺序。`frames()` 统计内部帧数，一个输入包可能含多帧。同一批需有相同的模式、带宽、编码声道数和帧长。总时长最多 120 ms，最多 48 帧。编码器会自动切换配置，遇到不兼容的有效包时可先输出当前批，调用 `reset()` 后再加入该包。
- `packet(paddedSize = 0)` 输出全部帧。`frameRange(first, count, paddedSize = 0)` 从零开始取连续的 count 帧。两者都不消耗帧。默认生成紧凑包，传入正数则填充到指定字节数。重复读取、重置或关闭后，先前返回的字节串仍可使用。
- 每个输入包和目标长度上限均为 65535 字节。只处理单路原始 Opus 包和普通全零填充。带非零扩展数据的包会被拒绝，以免拆分时丢失附加信息。不处理多流封装。帧结构校验不能证明压缩音频完整。
- 空批输出、越界取帧、目标过小、结构错误、超时长和不兼容的包抛出 ValueError，已加入的帧仍可读取。`close()` 可重复调用，关闭后读写抛出 RuntimeError。参见 [libopus 重组接口](https://opus-codec.org/docs/opus_api-1.5/group__opus__repacketizer.html)。

## 丢包时怎样处理

1. 发送端用 `setFec(true)` 和 `setPacketLoss(percent)` 告知编码器预期丢包率。是否写入冗余信息由当前编码模式和信号决定。
2. 若下一包可用，用 `packetHasFec(nextPacket)` 查询有无带内冗余。调用 `decoder.decodeFec(nextPacket, lostSamples)` 取得丢失时段的 PCM。再对同一包调用一次 `decoder.decode(nextPacket)` 解码当前时段。
3. 若没有可用的下一包，用 `decoder.conceal(lostSamples)` 估计丢失的时段。一个丢失时段只能推进一次解码状态。参数为每声道丢失的采样数，应是 2.5 ms 的整数倍，最多 120 ms。

见[丢包恢复测试](test/recovery.xl)。旧版类型名称、48 kHz 帧长标签、推荐码率与错误名称查询继续保留。

## 构建和验证

在仓库根目录使用 Python 3.10+、GCC 和本机 x64 的 xlang 运行目录执行。首次获取按 SHA-256 锁定的源码，之后可省略 `--fetch`。候选包包含上游的 COPYING 和 LICENSE_PLEASE_READ.txt。Linux 构建路径尚待实机验证。

```powershell
python -B tools/check_opus_extlib.py --work D:/xlang-dev-materials/core-extlibs --fetch --verify-rebuild
```

将脚本最后输出的包目录的父目录 `extlibs` 设为当前终端的 `XLANG_PACKAGE_PATH`，用 `xl run lib/bindings/opus/examples/roundtrip.xl` 试用。部署 Windows 独立程序时将 `native/xlang_opus.dll` 放在 EXE 旁。

验收使用同版本上游独立编译的 `opus_demo`，交换连续 12 帧、48 kHz、双声道、128 kbit/s 的扫频测试信号。分别核对包内容、最终区间值和解码 PCM，另测补偿算法延迟后的信噪比。数值仅描述这组测试信号。还把每 6 个参考包合并，核对紧凑包布局和逐帧拆分结果，用扩展解码两个填充到 2560 字节的 120 ms 包。因上游 opus_demo 限制每包最多 1500 字节，另给它解码四个填充到 1280 字节的 60 ms 包。两组结果分别与原顺序解码的 PCM 逐字节比较。
