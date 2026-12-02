# RSS 2.0 与 Atom

需要当前平台发布目录中的 RSS 1.0.0（ABI 1）和随包依赖。样本中的地址用于说明字段，课例用内存字符串完成读写。 [启动命令](../../README.md#开始运行)

## 读出订阅源字段

1. [读取频道和条目标题](01_read_titles.xl)
2. [识别 RSS 2.0 和 Atom](03_detect_rss_and_atom.xl)
3. [区分条目标识与页面地址](09_read_the_item_id_separately_from_its_link.xl)
4. [读取 Atom 的页面链接](05_pick_the_atom_page_link.xl)
5. [查找 Atom 条目的有效作者](06_read_an_atom_entrys_effective_author.xl)

Atom 省略 `rel` 时采用 `alternate`。本包的链接字段优先取第一个 `alternate`，找不到时取第一个带 `href` 的链接。作者字段按条目、来源、订阅源依次查找。 [RFC 4287](https://www.rfc-editor.org/info/rfc4287/)

## 生成并核对结果

1. [往返含特殊字符的标题](02_build_feed.xl)
2. [保留分开的分类值](04_keep_separate_category_values.xl)
3. [给无标题条目补充说明](08_supply_a_description_for_an_untitled_item.xl)
4. [生成 Atom 并读回继承的作者](07_build_an_atom_feed.xl)
5. [从选中的 XML 记录生成 RSS](10_build_a_feed_from_selected_xml_records.xl)

最后一课用 [XML DOM](../xml-dom/README.md) 读取源记录，再构造 RSS 条目。解析结果提供常用字段。作者来源和未映射的扩展数据可从原文查阅。 [RSS 2.0 规范](https://www.rssboard.org/rss-specification)

两端发布目录中的 `examples/extlibs/data_format/rss.xl` 组合生成 RSS 和 Atom，`rss_pair.xl` 提供一个条目的对照。包内 `extlibs/rss/examples/` 另有 `atom_links.xl` 和 `atom_author.xl`。
