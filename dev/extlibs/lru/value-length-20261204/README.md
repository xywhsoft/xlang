# lru 等长覆盖与计长快照

缓存节点记住值的字节长度。等长覆盖复用存储，并和普通覆盖一样
更新访问次序和频次；命中生成独立快照时不再扫描存储正文。
长度不等仍先分配后提交，失败不改内容或淘汰顺序；成功缩短会
归还旧空间。C ABI、XLang API、结果所有权和并发约束不变。

固定等长覆盖 C 从 1 次分配降为 0，XLang 从 3 次降为 2；在两种
x64 布局里用每节点 8 字节换取已知长度。四个新场景涵盖 LRU/LFU、
空值和 8 KiB、故障回滚、有效载荷释放、淘汰及独立快照。
保留原 32 个 C 和 60 个 XLang 预算用例，长度改变的 OOM 单测仍执行。

从原包根目录回放，保留行尾：

```text
git -c core.autocrlf=false -c core.whitespace=cr-at-eol apply --check --unidiff-zero /absolute/path/to/package.patch
git -c core.autocrlf=false -c core.whitespace=cr-at-eol apply --unidiff-zero /absolute/path/to/package.patch
```

[验收回执](../../../release-materials/provenance/lru-value-length-20261204.json)
记录两平台门禁、可回放交付和 Windows 安装复跑。原顶层 AOT 退役
M2 仍为发布阻断；本轮未改主线或 XRT。
