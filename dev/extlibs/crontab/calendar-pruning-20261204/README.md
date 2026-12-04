# crontab 稀疏日期搜索

不改变 cron 五字段语法、调用签名或包依赖。下一次触发仍是严格晚于输入时间的首个本地整分钟；搜索上限明确为经过的 8×366 个 24 小时日，包含上界。

XRT 的本地偏移严格小于一天。对每个 UTC 日，用同一组月、日、星期掩码检查前一天、当天、后一天，只有三个日期全都不匹配才跳过。可能匹配时仍使用真实本地时间，保留回拨、夏令时缺口和历史秒级偏移；跳过后从可能日的前一秒重新查询。每天都可能匹配的规则不执行日期预检。

跨 2100 年的闰日用例，触发时间不变，本地时间查询从 4,204,801 次降到 2,883 次；每分钟规则仍是两次。Linux 独立逐秒对照补充 8 项稀疏条件，包含日期线、整日跳过、回拨、负 Unix 秒和日期掩码交互。XLang 与 C 示例均展示了跨年份的闰日搜索。

在与验收记录中基线逐文件哈希一致的包目录应用 package.patch；在对应平台的发布目录应用 central-example.patch。两个补丁均从目标目录执行：

    git -c core.autocrlf=false -c core.whitespace=cr-at-eol apply --check --unidiff-zero <补丁绝对路径>
    git -c core.autocrlf=false -c core.whitespace=cr-at-eol apply --unidiff-zero <补丁绝对路径>

Windows 已同步到本机发布树；Linux 在原生文件系统上的隔离候选通过了验收，未修改本机 Linux 发布目录。验收日志、离线详情页和候选归档见 [验收记录](../../../release-materials/provenance/extlib-crontab-calendar-pruning-20261204.json)。
