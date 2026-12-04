# procps Windows RSS 最小权限

`memKb` 查询的是 Working Set，不读取目标的地址空间。当前 Windows
上 `K32GetProcessMemoryInfo` 接受有限查询句柄；旧版额外要求
`PROCESS_VM_READ`，会把可查询的进程报告为不可用。
见 [Microsoft GetProcessMemoryInfo](https://learn.microsoft.com/windows/win32/api/psapi/nf-psapi-getprocessmemoryinfo)。

独立 C 回归只限制它自己创建的子进程：验证旧权限请求真实被拒绝，
有限权限能查询，包函数连续查询 32 次且不泄漏句柄，子进程退出后返回
`-1`。不调整令牌、其他进程或系统设置。双语范例及 7 个生成原型
继续验证原接口与 KiB 单位。

补丁从原包根目录应用，保留原始文件字节：

```text
git -c core.autocrlf=false -c core.whitespace=cr-at-eol apply --check --unidiff-zero /absolute/path/to/package.patch
git -c core.autocrlf=false -c core.whitespace=cr-at-eol apply --unidiff-zero /absolute/path/to/package.patch
```

[回执](../../../release-materials/provenance/extlib-procps-query-rights-20261204.json)
记录发布版输入、双平台门禁、补丁回放及可恢复归档。
