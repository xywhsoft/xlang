# BLAKE2、BLAKE3、xxHash 的 Reader 输入配额

已知超限仍在正文读取前拒绝；长度未知或后续增长时按剩余配额请求，
探测到的超限字节仍可由调用方从原 Reader 读取。真实 Reader 错误保留
原貌；包自身的超限仍使用既有 `maxInput` 诊断，不发布部分摘要。

补丁只包含三个 Windows 源码包。共用测试与 xxHash 门禁与补丁同一提交。
验收结果、实际依赖指纹和可恢复归档见
[交付收据](../../release-materials/provenance/hash-reader-budget-20261204.json)。

```powershell
$patch = 'dev/extlibs/hash-reader-budget-20261204/package.patch'
git -c core.autocrlf=false -c core.whitespace=cr-at-eol apply --check --unidiff-zero --directory=release/win_x64 $patch
git -c core.autocrlf=false -c core.whitespace=cr-at-eol apply --unidiff-zero --directory=release/win_x64 $patch
```

默认门禁为 `tools/check_extlib_{blake2,blake3,xxhash}.ps1` 和对应
`.sh`。原顶层析构和私有构造器检查未调整预期。

两端仍可复现[顶层对象 AOT 析构错误](../../extlib_blockers/global_native_class_aot_fini.md)，
以及 [BLAKE2](../../extlib_blockers/blake2_private_adopt_constructor.md)、
[BLAKE3](../../extlib_blockers/blake3_private_adopt_constructor.md) 的专用构造器可见性问题。
链接记录了主线修复建议；私有构造器负例只检查编译，不执行。
