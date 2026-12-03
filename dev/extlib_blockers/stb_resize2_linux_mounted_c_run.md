# WSL 挂载盘上的 stb_image_resize2 C 直跑超时

2026-12-03，在本机 WSL Ubuntu 中以当前 `release/linux_x64` 复现：

```bash
cd /mnt/d/GIT/x-lang/release/linux_x64
timeout 120s ./xl run extlibs/stb_image_resize2/examples/padded_rows_c.c
timeout 120s "$PWD/xl" run "$PWD/extlibs/stb_image_resize2/examples/padded_rows_c.c"
```

两条命令均超时（`timeout` 退出 124），此前 stdout、stderr 都为空。
同目录的 `padded_rows.xl` 成功。以相同的 `xl`、`libxl.so`、
`libxlc.so` 和 C 源码在 Linux 原生文件系统做隔离验收，C JIT/AOT 均
输出六行预期内容，完整门禁和 ASan/UBSan 也通过。C 示例只从内存读入
五字节像素，不访问输入图片或外部应用数据。

目前未定位超时根因，也不能仅从一次隔离成功判断是 WSL、TCC 还是
加载路径的差异。建议主线先用单个 `#include "xrt.h"` 的 C 程序在两种
文件系统复测，再分别跟踪 C 源、头文件探测、TCC 重定位和入口执行耗时，
并记录本机并发负载。不要通过放宽通过条件来隐藏现象。

[运行收据与原始退出状态](../release-materials/provenance/stb-image-resize2-platform-runtime-20261203.json)。
