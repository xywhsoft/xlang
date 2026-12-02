# 图像推理、文字识别与局部特征

使用装有 `dinov3`、`rapidocr` 与 `xfeat` 0.1.0（ABI 1）的 Windows x64 发行目录。这三个包均依赖同一发行目录中的 ONNX Runtime 和 OpenCV。RapidOCR 还使用扩展包自带的三个 ONNX 权重与字符表。课程在临时目录写入小图和教学模型，结束后清理。运行课程无需下载模型或图片。

建议先完成 [ONNX Runtime 入门](../onnxruntime/README.md)，再依次看图像如何变成嵌入、如何读取文字结果，以及如何匹配局部特征。

## DINOv3 输入与嵌入

同目录的教学模型对一个 `[1,3,2,2]` 的输入张量沿高度和宽度做均值归约，得到 `[1,3]`。像素的三通道是可逐项核对的常量，因此适合确认预处理、输入名、张量形状与输出的生命周期。正式 DINOv3 权重的输入形状、归一化与输出节点由具体模型决定。 [ONNX ReduceMean](https://onnx.ai/onnx/operators/onnx__ReduceMean.html)

- [用微型模型核对图像通道和张量形状](../dinov3/01_read_channel_means_from_a_probe_model.xl)
- [释放输出后读取保存的嵌入 JSON](../dinov3/02_read_embedding_json_after_releasing_output.xl)
- [修正模型输入名称后重试](../dinov3/03_recover_from_a_wrong_input_name.xl)

## RapidOCR 文字识别

练习图使用高对比度印刷字形。课程调用发行包中的实际文本检测、方向分类与识别模型，从整段文字推进到逐项坐标、空结果与引擎复用。结构化输出的横坐标只比较先后，便于观察文字所在位置。 [RapidOCR 参数](https://github.com/RapidAI/RapidOCRDocs/blob/main/docs/install_usage/rapidocr/parameters.en.md)

- [识别图像中的两段印刷文字](../rapidocr/01_recognize_two_printed_fields.xl)
- [读取各识别项的文字和横向位置](../rapidocr/02_inspect_recognized_items_and_positions.xl)
- [区分空白图像和文件读取失败](../rapidocr/03_distinguish_blank_image_from_read_failure.xl)
- [复用已加载权重的识别引擎](../rapidocr/04_reuse_loaded_engine_for_a_second_image.xl)

## XFeat 局部特征

两个微型模型分别返回九个已知点与可一一对应的描述子。目标点相对查询点统一平移了 20、24 像素。课程把已知点送入扩展的实际匹配与几何估计，最后从统计值判断准备过的查询是否重复推理。正式模型会从像素提取描述子。 [XFeat 论文](https://openaccess.thecvf.com/content/CVPR2024/html/Potje_XFeat_Accelerated_Features_for_Lightweight_Image_Matching_CVPR_2024_paper.html)

- [处理模型路径错误](../xfeat/01_handle_a_missing_model.xl)
- [用九对特征点验证平移定位](../xfeat/02_locate_nine_points_with_known_translation.xl)
- [重用已准备好的查询特征](../xfeat/03_reuse_one_prepared_query.xl)

## 运行方法

在 Windows 发行目录中运行任意一课，例如：

```powershell
.\xl.exe run examples/learn/extlibs/rapidocr/01_recognize_two_printed_fields.xl
```

课程源码顶部有相应命令、预期输出和一项改动练习。独立程序通过课程验收器部署 ONNX Runtime 和 OpenCV 所需的 DLL，以及 RapidOCR 权重和词表，其目录结构与发行包一致。
