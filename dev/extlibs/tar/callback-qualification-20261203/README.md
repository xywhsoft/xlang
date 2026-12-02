# TAR 类型化回调候选

两个 XLang 回调参数由任意 `var` 改为带签名的 `func`；C 公开
`xrtTarReaderExtractWhere` /`xrtTarReaderExtract` 保持不变。
同步 thunk 保留闭包和原始异常。名称作为字节视图进入 thunk，用户收到
独立字符串；类型名用固定文本，整数不再生成 xvalue 与调用帧。
同一个 Reader 的移动操作在回调期间受检拒绝，其他 Reader 可用。

候选含 C/XLang 范例、集成测试、错误签名/错误动态值测试和分配对照。
生成 C 核对两条回调 ABI；Linux 独立 C 范例使用 ASan/UBSan。
Windows/Linux 各通过 24 项（含 6 个独立程序及预期编译拒绝）。
固定 32 次选择回调、一次性 XCall 创建不计入测量：Windows XRT
分配 389→296，Linux 387→294。名称仍须材料化为用户可保存字符串，
不将分配降幅外推到所有归档或整个运行时。

```powershell
python tools/check_extlib_tar_callbacks.py --root . --runtime <candidate> --baseline release/win_x64 --out <new-directory>
```

恢复补丁以已经验收的 TAR 选择提取版为基线。可先用
`git -c core.autocrlf=false apply --check --unidiff-zero` 核对。
不要单独把候选装到发行目录：现行 IDE 资料绑定与编译器实际哈希不同，
完整目录门禁拒绝安装。需要先恢复匹配的标准库/编译器资料，再从候选
源重新生成、验收并成对发布。覆盖与回滚 RFS 仍独立未决。

两个命令来自共享前端提取，候选资料与来源校验通过；真实 IDE 分别
执行限定帧渲染并显示新签名。正式绑定门禁仍返回
`Catalog compiler changed: xl.exe`：现行目录绑定 `45cabcb2...`，
实际发布编译器为 `ff7e5c7d...`。未改旧目录绑定或绕过检查。

[证据与外部恢复材料](../../../release-materials/provenance/tar-callback-candidate-20261203.json)。
