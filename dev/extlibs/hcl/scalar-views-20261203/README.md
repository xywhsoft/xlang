# HCL 标量借用读取

标量查询只遍历一遍整文档。缺失直接返回默认值；裸值和无转义引号值引用
输入中的连续区间。含转义引号值继续使用同一解码器，保留内存首错。文本
查询的结果所有权和公开的 C / XLang 签名不变。

相同 C 夹具对原实现和候选实现进行第 0 次分配故障注入。9 种常见读取
原先均需要临时分配，候选均可成功返回正确结果及错误状态。转义、空串、
坏文档仍走对应错误处理。C / XLang 范例同时校验裸值、引号和转义，
保留相同的六行输出。该结果只针对直接测试的输入，不是全链路性能承诺。

从仓库根目录验证：

```powershell
pwsh -NoProfile -File release/win_x64/extlibs/hcl/test/check.ps1
```

```sh
bash release/linux_x64/extlibs/hcl/test/check.sh
bash release/linux_x64/extlibs/hcl/test/check_gate_diagnostics.sh
```

`package.patch` 相对于发布目录中 2026-11-02 已安装的 HCL 输入，路径
以单个平台发布根目录为基准，同时包含公共 C 范例的重定位。使用
`git -c core.autocrlf=false apply --check --unidiff-zero <patch>` 验证。
还原整包时可使用[交付记录](../../../release-materials/provenance/hcl-scalar-views-runtime-20261203.json)
中的源码归档。历史 Linux 无诊断退出仍没有根因证据；本轮保留 R 状态。
