# XML SAX 流式输入限额

push/pull 请求以剩余预算为上限，不再先消费任意 32 KiB。到达上限后，零字节有界读取通过公开 XRT API 检查 EOF；超限只窥视一个字节，并留给借用 Reader。未触及边界不分配额外缓冲；边界探测创建一个空 Buffer，真实读取或分配失败保持 IO/MEMORY 分类。不改变已知内存输入的预检及公开签名。

固定原生夹具覆盖三种短读粒度、三种所有权/消费形态，以及 EOF、超限、截断、读取 RANGE 和 MEMORY。相同 45 个组合旧包 0 项符合，新包全部符合。C/XLang 目录范例按精确 UTF-8 字节限额取得原有黄金输出。

在与验收收据基线一致的 `release/<平台>/extlibs/xml.sax` 应用 `package.patch`：先运行 `git -c core.autocrlf=false apply --check --unidiff-zero <补丁绝对路径>`，再去掉 `--check`。Linux 本机未安装 ElementTree；全树互通在完整隔离候选验证，实际发布组合另验 SAX 双语及 DOM JIT/AOT，未增装依赖。公开 Reader 类型仍未导出，不签收整包。

[验收记录](../../../release-materials/provenance/xml-sax-input-budget-20261204.json)
