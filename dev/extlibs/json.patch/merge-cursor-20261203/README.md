# JSON Merge Patch 顺序遍历与失败原子性

每个对象按插入顺序借用其键和值，目标仍为独立副本。相同 4,096
项的混合有效/缺失删除夹具中，旧索引路径对应的 8,390,656 次底层
推进降到 4,096 次；正常结果不变，不以次数比代替耗时。

增设实际 XRT 删除故障检查：仅在测试中持有待删对象的 backing，
迫使删除走写时复制并在该分配点注入失败。旧接口返回包含部分写入
的对象并设置内存错误，新接口返回失败、保留首个错误、完整退出
两个迭代器。关闭注入后可重试；缺键删除仍是空操作。双语
`guarded_update` 范例使用同一输入和六行预期输出。

从仓库根目录运行完整门禁：

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File release/win_x64/extlibs/json.patch/test/check.ps1
```

```sh
bash release/linux_x64/extlibs/json.patch/test/check.sh
```

恢复补丁相对于已安装的计长输出版本（`707299350`），使用
`git -c core.autocrlf=false apply --check --unidiff-zero <patch>`
核对。两平台证据、完整 ZIP 和离线详情见
[交付记录](../../../release-materials/provenance/json-patch-merge-runtime-20261203.json)。
