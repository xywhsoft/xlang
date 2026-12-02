# Terraform state 双平台验收

由公开只读视图读取解析所得 XRT 值和 XLang 字典，不把文档复制或序列化。
资源地址列表与查找共享验证和片段顺序；查找逐段比较、保留重复地址检查，
不分配临时地址缓冲。只对实际返回值取得所有权。XLang `lineage()` 接管
原生 UTF-8 分配，生成 C 仍有一个 `strlen`，没有额外正文复制；C 原生借用接口仍保留。

同一 C 夹具下命中/未命中均从 1 次 XRT 分配降至 0 次；这是故障注入计数，
不外推耗时。地址列表仍分配结果并通过 5 个实际故障点。Windows 28 进程阶段；
两平台各 7 个独立程序，包含 C/GCC、宿主内 C、XLang、双语七行固定输出，
Linux 有 ASan/UBSan。强化用例从独立函数构造字典，释放源后读取返回值，
同时验证非法属性类型不会留下借用。完整库验证只用合成 state。

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File release/win_x64/extlibs/terraform_state/test/check.ps1
```

```sh
bash release/linux_x64/extlibs/terraform_state/test/check.sh
```

`release/` 不进 Git；`package.patch` 相对于 `release/win_x64/extlibs/terraform_state`。
用 `git -c core.autocrlf=false apply --check --unidiff-zero --directory=<包目录> <补丁>`
核对基线。恢复 ZIP、验收范围和完整指纹见
[发布证据](../../../release-materials/provenance/terraform-state-extension-runtime-20261203.json)。
