# stb_image_write BMP 实长输出

已知长度的 BMP 一次分配实长结果区，STB 回调只做有界拷贝并更新
有效长度，不再调用通用追加；实际字节数有偏差则不交付。对
2,047 × 1,024 灰度图，结果少保留 532,643 字节并省去 101,393 次
通用追加调用，不把这两个数字表述为端到端提速或消除必要拷贝。

非 PNG 结果头、BMP 正文分配失败不再覆盖 XRT 的首因。五条预置
失败测试同时阻止再次构造错误对象。另逐像素校验 108 种 BMP
的灰度、颜色、alpha、行顺序和填充，保留原八个限额场景、真实
OOM 及五格式 C/XLang 文件对照。

在原始包根目录回放，保留行尾：

```text
git -c core.autocrlf=false -c core.whitespace=cr-at-eol apply --check --unidiff-zero /absolute/path/to/package.patch
git -c core.autocrlf=false -c core.whitespace=cr-at-eol apply --unidiff-zero /absolute/path/to/package.patch
```

[回执](../../../release-materials/provenance/stbiw-bmp-output-20261204.json)
记录双平台验收、Windows 同步、Linux 隔离归档及离线详情页。
公开 API/ABI、IDE 命令及范例写法不变；解码依赖的 M3 尚未关闭。
