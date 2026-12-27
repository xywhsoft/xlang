# clip 2.0.0

在 Windows x64 上运行 [CLIP ViT-B/32](https://huggingface.co/Xenova/clip-vit-base-patch32) 图文双编码模型。可用一句话搜索照片，也可给定图片从候选描述中找最匹配的一条。两个编码器在同一空间输出 512 维单位向量。

## 准备和运行

需要本仓库 [tokenizers 2.0.0](../tokenizers/README.md) 候选包、[ONNX Runtime 1.24.1](https://github.com/microsoft/onnxruntime/releases/tag/v1.24.1) 的 CPU 库及 x64 的 Visual C++ 运行库。候选包内含以私有名称加载的 ONNX Runtime 和许可文件。将已解压的 `clip`、`tokenizers` 放在同一个扩展目录，确保使用正确版本。AOT 程序需要 `xlang_clip.dll`、`xlang_clip_ort.dll` 和 `xlang_tokenizers.dll`。

模型、分词器配置及照片单独准备。以下命令使用验证器在外部目录下载并校验的文件，输出 `cat`。

```powershell
$d = "D:/xlang-dev-materials/core-extlibs/downloads"
xl run examples/classify.xl -- "$d/clip-vit-b32-text_model_quantized.onnx" "$d/clip-vit-b32-vision_model_quantized.onnx" "$d/clip-vit-b32-tokenizer.json" "$d/clip-chelsea.png"
```

[完整示例](examples/classify.xl) 演示按候选描述分类。反向搜索可先保存图片向量，再对不同查询重复使用。

```xl
import clip

func search(clip.Model encoder, string query, array<string> paths) as int
    array<array<float>> features = []
    for path in paths
        features.push(encoder.encodeImage(file.readBytes(path)))
    end
    return clip.bestMatch(encoder.encodeText(query), features)
end
```

## 调用约定

- `Model(textPath, imagePath, tokenizerPath, threads=1)` 接收可信的两份独立 ONNX 和配套 tokenizer.json。文本模型的端口为 `input_ids → text_embeds`，视觉模型为 `pixel_values → image_embeds`，输出均为 [1, 512]。每个实例独占两份会话，串行使用，可重复 `close()`。
- `encodeText(text)` 使用配套词表及分词规则，含起止标记最多 77 个词元，超长内容截断，短序列用结束标记填充。单次文本限 64 KiB。
- `encodeImage(data)` 接收最多 64 MiB 的编码图像字节，使用 Windows Imaging Component 解码首帧为 RGB，已测 PNG 和 JPEG。不应用 EXIF 方向，忽略透明度。`encodeRgb(data, width, height)` 接收逐行紧密排列的 RGB8。单边最长 32768 像素，总像素最多 33,554,432。
- 短边按双三次插值缩放到 224，中心裁出 224×224，按模型指定的 RGB 均值、标准差归一化并转换为 NCHW。输出为 `array<float>`，关闭模型后仍可读取。
- `similarity(a, b)` 返回余弦相似度，零向量按 0 处理。`bestMatch(query, choices)` 返回最高分的下标，平分取最早一项。相似度不表示分类概率。旧版名称、维度与 `cosineSimilarity` 继续可用，逗号分隔的数值现支持负数与小数。
- 非法向量、尺寸、模型端口和图像抛出 `ValueError`，关闭后使用抛出 `RuntimeError`，文件和分词器错误向调用者传播。当前仅验证上述模型组合及 Windows x64 CPU。

## 验证

在仓库根目录使用 Python 3.12、NumPy、Pillow、MinGW-w64 GCC / G++、dlltool 与当前 xl 运行下列命令。验证器默认读取 tokenizers 候选报告中的归档，也可以用 `--tokenizers` 指定相同摘要的 ZIP。

```powershell
python -B tools/check_clip_extlib.py --work D:/xlang-dev-materials/core-extlibs --fetch --verify-rebuild
```

测试对照 Python tokenizers、Pillow 和 ONNX Runtime，核对文本与图像的六组向量及两个检索方向。三张测试照片来自 [scikit-image 数据集](https://scikit-image.org/docs/stable/api/skimage.data.html)。考虑到 JPEG 解码差异，要求对应特征的余弦相似度大于 0.99，文本与 PNG 则要求大于 0.99999。模型、照片与 Python 环境均不打入扩展归档。
