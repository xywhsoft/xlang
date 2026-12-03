# Redis 命令编码预检

先读取参数视图计算 RESP 命令的线长，再预留一次输出空间。超限报文
不复制正文；字符串终止符不计入线长。原有类型、协议、C ABI 与
公开 XLang 签名保持不变。

固定 193 项夹具中，文本/二进制重分配次数由 12/11 降为 1/0。
用真实 1 MiB 值构造 64 参数的超限命令，旧两入口各先暂写
66,061,059 字节，新两入口均为 0。保留故障注入、UTF-8/内嵌 NUL
的逐字节对照及原协议矩阵。这里不估算整体网络吞吐。

从仓库根目录验证 Windows 离线门禁和 Linux 本地真服务门禁：

```powershell
pwsh -NoProfile -File release/win_x64/extlibs/redis/test/check.ps1
```

```sh
bash release/linux_x64/extlibs/redis/test/check_live.sh
```

恢复补丁以旧 Windows 发布根为基准，涵盖包和中央范例。归档和
校验指纹见[交付记录](../../../release-materials/provenance/redis-command-size-runtime-20261203.json)。

同日补验：未修改回环原件的 Windows 完整离线门禁 64/64，通过临时
Redis 真服务及发布目录回环复验。Windows 已安装与原归档逐字节
相同的候选，无需第二份源码补丁。初次未定位的断言和 Linux 历史
挂载盘超时不宣称解决。
[Windows 同步及证据](../../../release-materials/provenance/redis-windows-qualification-runtime-20261203.json)。
