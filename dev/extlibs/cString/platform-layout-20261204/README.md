# cString：发布布局复验

修正包门禁和离线详情页中的平台发布路径。Linux 的输入指纹收集会传递
目录枚举和摘要错误，不再将空输入误记成有效快照。CRT 声明、公开接口、
独立范例和黄金输出均未修改。

从仓库根目录运行：

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File release/win_x64/extlibs/cString/test/check.ps1
```

```bash
bash release/linux_x64/extlibs/cString/test/check.sh
```

Linux 当前安装树未启用此包，使用同布局的原生文件系统快照验收。
两端现能运行到原本应通过的 `records.xl`，但主线仍拒绝 `c_size`
插值；保留失败，不用强转绕过。

`package.patch` 相对包目录，可用 `git apply --check --unidiff-zero` 复验。
详细结果见[验收收据](../../../release-materials/provenance/cstring-platform-layout-20261204.json)。
