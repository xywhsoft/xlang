# 本机 OpenCV 练习

[返回扩展库路线](../README.md)

准备 xlang 0.6.2 的 Windows 发行目录和 OpenCV 扩展 0.1.0。运行时使用包内 `extlibs/opencv/bin/` 的 `opencv_xlang.dll` 和它旁边的 OpenCV 动态库。

从仓库根目录运行以下命令。从发行目录执行时，删除命令中的 `release/win_x64/` 前缀。

```powershell
./release/win_x64/xl.exe run examples/learn/extlibs/opencv/01_grayscale_channels.xl
./release/win_x64/xl.exe run examples/learn/extlibs/opencv/02_resize_image.xl
```

灰度课先输出彩色图像的 `3` 个通道，再输出灰度图像的 `1` 个通道。缩放课依次输出 `2x1` 与 `4x3`。两课都在程序中生成小图，使用后释放图像并删除临时目录。

用 `xl build` 生成的独立程序也需要这组动态库。可以在程序旁保留 `extlibs/opencv/bin/` 的目录布局，或用 `OPENCV_XLANG_DLL` 指向桥接库。使用课程验收器检查 AOT 时，它会为临时程序复制这两个动态库。
