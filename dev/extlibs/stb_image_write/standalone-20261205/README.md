# stb_image_write 独立发布

[交付回执](../../../release-materials/provenance/stbiw-standalone-release-20261205.json)记录源码归档、恢复补丁和两平台验证。归档路径相对平台发布目录，包含 `extlibs/stb_image_write` 和两份中央范例，不含解码器、图片素材或 Pillow。恢复前核对 SHA-256，不覆盖已有不同内容的文件。

`package-examples.patch` 应在旧的平台发布目录副本中使用 `git -c core.autocrlf=false apply --unidiff-zero` 重放。默认门禁需要安装了 Pillow 的 Python 3，仅用于独立读回范例，不影响使用这个包。
