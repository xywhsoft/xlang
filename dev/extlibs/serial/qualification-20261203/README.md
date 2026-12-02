# Serial 双平台验收

`Serial.read` 直接接管 XRT 分配的计长字符缓冲，不再先生成 Buffer。
同一预算探针在旧实现报 MemoryError，新实现读非空回环只用一次 XRT
分配。C 测试确认分配失败不消费、零长度不分配、NUL 与结果寿命；
跨读取边界的无效 UTF-8 仍报 ValueError。新增 `xserial_read_text`
是独立、可调用的 C API；现有 ABI 和 XLang 公共签名不变。

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File tools/check_extlib_serial.ps1
```

```sh
sh release/linux_x64/extlibs/serial/test/check.sh
```

双平台通过旧的纯 class 和串口析构复现、双语回环及 JIT/AOT。
Linux 使用 sanitizer 和实际内核 PTY；Windows 验证串口超时配置。
物理设备、热拔插、驱动差异及 macOS/BSD 未验收。

`release/` 不进 Git；`package.patch` 相对于原始 Windows serial 包，
`examples.patch` 相对于 `release/win_x64/examples/extlibs/system`。
用 `git -c core.autocrlf=false apply --check --unidiff-zero` 检查对应基线。
Linux 旧包的两个文件仅换行符不同，可使用同一验证 ZIP。
详见[发布证据](../../../release-materials/provenance/serial-extension-runtime-20261203.json)。
