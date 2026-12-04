# R-tree 极端坐标评分

在一次择路或分裂中对所有候选使用共同的轴尺度，避免面积上溢、
下溢或钳位把本可分辨的候选变成同分。评分变换不写回实际坐标。
分裂复用初始矩形面积并增量合并两个评分框，没有额外堆分配。

普通、过大面积、过大跨度、大幅下溢、最小非零 double 五档，
分别核对两簇分裂和选择已包含目标的分支。Windows 原版各错 1 档，
Linux 窄 `long double` 各错 3 档，新版均为 0。两组普通布局合计
128 次查询的输出和顺序相同，不能外推为任何搜索顺序保证。
C/XLang 范例加一组大坐标实际分裂和查询。

在旧包根目录回放，保留行尾：

```text
git -c core.autocrlf=false -c core.whitespace=cr-at-eol apply --check --unidiff-zero /absolute/path/to/package.patch
git -c core.autocrlf=false -c core.whitespace=cr-at-eol apply --unidiff-zero /absolute/path/to/package.patch
```

[回执](../../../release-materials/provenance/rtree-area-scale-20261204.json)
记录原始输入、两档 sanitizer、完整门禁和发布目录核验。既有顶层
AOT 退役问题仍未关闭；没有修改主线或 XRT。
