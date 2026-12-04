# stb_image 有界头部探测

`info` / `isHdr` 给 stb_image 的公开回调传入有界 XRT 文件视图，不再读入整份编码文件。已知输入大小仍在探测前验证，头部只用于像素限额预检；返回的像素数据长度按实际解码后的宽高与通道计算。保留真实文件故障首因及畸形文件拒绝，不修改 vendor、公开 API 或 ABI。

8 MiB 辅助块夹具验证跳读和 64 KiB XRT 堆预算；原生回归另有 22 个文件故障组合与一个真实的 RGBE 像素。双语范例使用同一图片先取元数据，再解码。私有裸句柄构造器的编译器负例只做 `xl check`，不执行。

先用 `git -c core.autocrlf=false -c core.whitespace=cr-at-eol apply --check --unidiff-zero <补丁绝对路径>` 核对，再移除 `--check` 应用。`package.patch` 以 `release/<平台>/extlibs/stb_image` 为根，`central-examples.patch` 以 `release/<平台>` 为根。[验收收据](../../../release-materials/provenance/stb-image-bounded-probe-20261204.json)。
