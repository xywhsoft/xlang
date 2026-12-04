# stb_image_resize2 输出缓冲与分配错误

按确定后的像素长度分配，由 XRT Buffer 直接接管，stb 向结果区写出，
不为追加预留，也不增加像素复制。普通和逐块分配失败均沿原路径清理，
保留 XRT 根因，只在没有根因时报告缩放值错误。

2,048 × 1,025 RGBA 两种颜色模式实测分别少保留 1,839,437 字节。
测试逐像素核对不透明常量，且覆盖普通 6 个、逐块 46 个预置分配故障；
旧实现每次覆盖错误并试图再次分配，新实现两项均为零。
包内双语 Buffer 范例及真实 PNG 集成范例保留，接口和布局不变。

在上一版包根目录回放，保留原始行尾：

```text
git -c core.autocrlf=false -c core.whitespace=cr-at-eol apply --check --unidiff-zero /absolute/path/to/package.patch
git -c core.autocrlf=false -c core.whitespace=cr-at-eol apply --unidiff-zero /absolute/path/to/package.patch
```

[验收回执](../../../release-materials/provenance/stb-image-resize2-exact-output-20261204.json)
记录输入、两平台全门禁、同步和归档。原挂载盘问题未定位，解码依赖
的 M3 尚未关闭；不据本次通过把包提升为 G。
