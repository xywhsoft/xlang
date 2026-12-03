# 纯 Buffer 与 PNG 集成验收

`package.patch` 相对于平台运行目录，用
`git -c core.autocrlf=false -c core.whitespace=cr-at-eol apply --check --unidiff-zero <patch>`
核对，再去掉 `--check` 应用。它包含包的验收入口、纯 Buffer 边界
及文档；PNG 集成的同尺寸检查保留在仓库跟踪的
`test/cases/extlib_stb_image_resize2.xl`。

默认门禁仍要求 `stb_image` 和 `tiny.png`；不含解码器的运行目录
应显式选择 Windows 的 `-BufferOnly` 或 Linux 的 `--buffer-only`。
归档只用于恢复缩放包，不安装 `stb_image`，也不替换 XRT 或编译器。
验收范围和证据见
[交付收据](../../../release-materials/provenance/stb-image-resize2-buffer-gate-runtime-20261203.json)。
