# Redis Windows 回环门禁的未定位断言

2026-12-03，使用当前 Windows 发布 `xl.exe/xlc.dll` 与
`redis` 命令预检候选。两次完整门禁先通过 C 检查、独立 RESP 参照、
分配故障、普通范例及 500 次 TCP 复用，然后在
`TCP fragmented/error/deadline` 阶段退出 1：

```text
uncaught xlang error: AssertionError: AssertionError
uncaught xlang error: AssertionError
runtime retirement incomplete or failed
```

在隔离的仓库根运行完整入口：

```powershell
pwsh -NoProfile -File release/win_x64/extlibs/redis/test/check.ps1
```

失败阶段在发布根下实际执行的是
`xl.exe run extlibs/redis/test/command_loopback.xl`。同一个失败阶段命令
单独运行，在旧包和候选包均成功；绝对路径与逐条断言加位置的控制也成功。
未找到稳定的更小失败用例，不能把它认定为新编码器缺陷、时序问题或
已确认的主线错误。门禁没有跳过或放宽这条断言。

后续先隔离同门禁连续执行 TCP 预检、500 次复用和回环测试的影响；
若再现，记录失败断言位置、连接状态和单调时钟读数，并将异常与随后
退役诊断分开。当前 Linux 同源码在完整离线与隔离 Redis 服务门禁通过，已
安装；Windows 保留原包和候选归档，不以单独通过覆盖原始失败。

原日志和各控制的哈希见[交付记录](../release-materials/provenance/redis-command-size-runtime-20261203.json)。
相对路径复验另在
`F:/xlang-validation/redis-command-size-20261203/{baseline,candidate}-relative.json`。
