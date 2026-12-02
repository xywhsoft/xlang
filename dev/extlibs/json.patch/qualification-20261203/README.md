# JSON Patch 计长文本验收

`encodePointer` 按字节长度借用键，接管一次分配的 XRT 编码缓冲，
不生成中间 `var`。空键、内嵌 NUL、多字节 UTF-8、255/256 字节边界
和分配失败均有用例。C 可用 `xjsonpatch_encode_pointer_text`，
原 C/XLang 签名保持不变，两语言范例同输出。

完整门禁保留原有 C 独立语义参照、OOM、输入不变、双语和 JIT/AOT；
使用现行 Win/Linux 发行目录而不是旧的平铺布局：

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File release/win_x64/extlibs/json.patch/test/check.ps1
```

```sh
bash release/linux_x64/extlibs/json.patch/test/check.sh
```

原字典/补丁数组复现与真实字面量用例不跳过。这里只移除编码结果的
装箱和复制；通用 `has` 仍走既有快照，公开借用接口尚没有覆盖全部
类型的「键缺失／存在且值为 null」结果。不可把这些状态合并换取性能。

`package.patch` 相对于原包，用
`git -c core.autocrlf=false apply --check --unidiff-zero <patch>` 检查。
[门禁与恢复归档](../../../release-materials/provenance/json-patch-extension-runtime-20261203.json)。
