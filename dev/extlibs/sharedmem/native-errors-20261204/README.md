# sharedmem 原生失败诊断

保留 `create/open/unlink` 系统调用的原生失败码，使用 XRT 错误对象
的 `SystemCode`，不借用模块错误码字段。详细消息区分打开共享段、
查询大小和映射视图等阶段。空句柄读写是参数错误，有效句柄的越界
仍是范围错误；共享内存布局和公开函数签名不变。

真实未找到/同名映射覆盖 Windows 和 Linux 的平台错误码。映射视图
故障注入后立即复用同一个名称，检查清理是否完整。双语快照范例
演示两种错误分类和随后恢复，C 还读取原生错误码。

在旧包根目录校验并应用补丁，注意保留源包的原始行尾：

```text
git -c core.autocrlf=false -c core.whitespace=cr-at-eol apply --check --unidiff-zero /absolute/path/to/package.patch
git -c core.autocrlf=false -c core.whitespace=cr-at-eol apply --unidiff-zero /absolute/path/to/package.patch
```

[验收回执](../../../release-materials/provenance/extlib-sharedmem-native-errors-20261204.json)
记录精确来源、归档、回放和执行证据。M2/M3 必过负项不由本补丁跳过。
