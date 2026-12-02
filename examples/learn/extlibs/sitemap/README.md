# 站点地图与 robots.txt

用本地字符串生成页面地图、地图索引及路径规则，逐项读回并核对。需要 Windows 或 Linux 发布目录中的 Sitemap 1.0.0（ABI 1）与其 XML SAX 依赖。课例使用保留的示例域名，无需网络连接。[启动命令](../../README.md#开始运行)

## 生成并读取地图

1. [往返带查询参数的页面地址](01_round_trip_page_url.xl)
2. [往返页面的可选元数据](04_round_trip_optional_page_metadata.xl)
3. [生成指向两份地图的索引](02_index_two_sitemaps.xl)
4. [按根元素选择解析入口](05_select_the_parser_for_the_document_root.xl)
5. [检查页面地址字段的命名空间](06_check_the_namespace_of_a_page_address.xl)
6. [检查必填的页面地址](11_require_an_address_when_building.xl)

`urlset` 存放页面条目，`sitemapindex` 存放子地图地址。先用 XML SAX 的[命名空间短课](../xml-sax/05_read_namespace_uri_and_prefixed_name.xl)比较命名空间 URI 和带前缀名称。

## 检查本地路径规则

1. [比较较长的允许规则与较短的禁止规则](03_compare_robots_rules.xl)
2. [按完整产品标识选择规则组](07_choose_the_exact_robots_agent_group.xl)
3. [用通配符和末尾锚点匹配路径](08_anchor_a_robots_rule_at_the_end.xl)
4. [在长度相同时采用 Allow](09_allow_a_robots_path_when_rules_tie.xl)
5. [从 robots.txt 提取地图声明](10_read_sitemap_declarations_from_robots.xl)

这些练习检查当前包对固定规则的解释。规则结果应用于传入的产品标识和路径。

## 综合练习

[从 XML 事件建立站点地图](12_build_a_sitemap_from_xml_events.xl)。从事件中收集页面地址，再生成并读回地图。平台发布目录中的 `examples/extlibs/data_format/sitemap.xl` 和 `sitemap_pair.xl` 展示了地图、索引和路径规则的组合用法。包内 `extlibs/sitemap/examples/robots_policy.xl` 可用于继续核对规则组与地图声明。
