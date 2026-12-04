# units 十进制与半秒边界

复用 XRT 的 binary64 十进制转换，原有词法只切出数字，不允许调用方
输入指数。SI 字节倍率在转换前合入十进制；IEC 仍用精确的 2 的幂缩放。
组合时长对每个数字字段正确舍入后仍以浮点累计，不承诺精确十进制总和。

长、短时长格式截出整数部分后比较小数部分，避免中间加法把略低于半秒
的值进到下一秒。恰好半秒仍远离零，两种格式都不输出负零。
无 API、ABI、包依赖或输入语法变动。

本包补丁从原 `extlibs/units` 目录应用；语言范例补丁从平台发布目录应用。
先核对回执内的校验值及原始文件行尾：

```text
git -c core.autocrlf=false -c core.whitespace=cr-at-eol apply --check --unidiff-zero /absolute/path/to/package.patch
git -c core.autocrlf=false -c core.whitespace=cr-at-eol apply --unidiff-zero /absolute/path/to/package.patch
```

对 `central-example.patch` 使用同样命令。两份补丁均与实测候选逐字节
比对。[回执](../../../release-materials/provenance/extlib-units-decimal-precision-20261204.json)
记录双平台门禁、4,682 条独立有理数对照及可恢复归档。
