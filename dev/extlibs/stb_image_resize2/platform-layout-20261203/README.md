# stb_image_resize2 发布布局收口

库本体、stb 头、公开 C ABI 与 XLang API 不变。修正两端包门禁的发布路径、
移动后的 C 范例 include，以及中央用例定位图片的方式。
由 `xl run` 启动时默认从程序旁找图；独立产物测试显式传入同一个夹具。

- Windows 以 `release/win_x64` 测试并更新既有包和 C 图片例。
- Linux 在原生文件系统用实际 `linux_x64` 编译器和配齐的依赖做完整验收，
  含 ASan/UBSan。实际发布目录只安装不依赖解码包的 Buffer 缩放包，
  其中 XLang 内存例已复验；在 WSL 的 `/mnt/d` 直跑 C 内存例，
  相对、绝对路径均超出 120 秒且无诊断。相同源码在原生文件系统的
  C JIT/AOT 正常，不归因为缩放算法。图片集成另需 `stb_image` 与
  `examples/extlibs/assets/tiny.png`，未将其一同安装。
- 两端各执行 8 个 AOT 产物。保留 360 个 C 行布局、40 个 XLang 布局、
  普通/逐块 24/154 个分配故障点及 21 个原生分配上下文故障点。
- `stb_image` 的访问控制仍由主线负责。Windows 仅执行该负例的
  `check`，仍被接受；未运行负例，验收矩阵保持 R。

`package.patch` 相对于平台发布目录，从更新前 Windows 包和 C 图片例回放。
独立源归档、逐文件 SHA256、测试记录及离线详情见
[交付收据](../../../release-materials/provenance/stb-image-resize2-platform-runtime-20261203.json)。
中央测试源码另由 Git 跟踪，不在包补丁中维护第二份。
