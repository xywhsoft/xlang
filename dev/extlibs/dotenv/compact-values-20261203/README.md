# dotenv 值的精确分配

解析器先确定值的起止位置。裸值、单引号值和无转义双引号值仅复制必要
字节；含转义的双引号值按解码后的长度分配。输入字节上限仍包含注释和
空白，配置仍拥有独立的值。没有新增公开接口。

同一 C 夹具在六种值后分别加 1 MiB 尾部，比较 XRT 活动分配字节；旧版
比短输入合计多保留 6 MiB，本版合计多保留 0 字节。夹具同时核对源缓冲区
改写后、超配额解析失败后配置值不变，以及释放后内存计数回到基线。

从仓库根目录运行聚焦门禁：

```powershell
pwsh -NoProfile -File release/win_x64/extlibs/dotenv/test/check.ps1
```

```sh
bash release/linux_x64/extlibs/dotenv/test/check.sh
```

Linux 需先解压候选包；两端默认门禁的已知主线 M2 退役用例仍要求成功，
本次保留退出 1，不把它改成预期通过。恢复补丁以 2026-11-02 交付后安装的
包文件为基准，从包根目录用
`git -c core.autocrlf=false apply --check --unidiff-zero <patch>` 核对。
完整源码与双平台证据见[交付记录](../../../release-materials/provenance/dotenv-compact-values-runtime-20261203.json)。
