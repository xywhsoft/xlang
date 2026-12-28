# XCRON 日历与调度示例

前七课使用固定输入。第 8、9、13 课使用系统时钟，有界等待任务到期或其他线程唤醒，无需网络。使用已安装配套扩展的编译器，从安装目录执行以下命令。Linux 用 `./xl`，换一个文件名即可运行下一课。

```powershell
.\xl.exe run extlibs/xcron/examples/diagnose.xl
```

| 顺序 | 读代码时注意什么 | 预期输出，每个分行用「、」隔开 |
| --- | --- | --- |
| 1 [诊断](diagnose.xl) | 小时越界后如何找到错误字节 | `2`、`true` |
| 2 [五字段](next_utc.xl) | 从纪元后的第 1 毫秒起找下一个整刻钟 | `900000` |
| 3 [六字段](seconds.xl) | 秒字段放在开头，毫秒必须恰好对齐 | `true`、`false` |
| 4 [窗口边界](next_boundary.xl) | 是否包含起点，何时没有命中 | `60000`、`120000`、`true` |
| 5 [民用时间](leap_day_civil.xl) | 公历 2100 年不是闰年，跨年搜索二月末 | `2104 2 29` |
| 6 [分步搜索](month_budget.xl) | 观察 `PENDING`，每次只多检查一个月 | `2104 2 29` |
| 7 [重置游标](reset_cursor.xl) | 搜索命中后再设定新的窗口 | `60000`、`120000` |
| 8 [按秒执行任务](schedule_job.xl) | 注册任务，在等待线程派发回调并移除 | `job ran`、`dispatched 1` |
| 9 [唤醒等待](wake_scheduler.xl) | 工作线程通过独立句柄唤醒调度器 | `woken 0` |
| 10 [连续查找本地分钟](local_schedule.xl) | 使用 Unix 秒并排除起始时刻 | `two local appointments` |
| 11 [描述本地规则](describe_local.xl) | 用包别名迁移 crontab 调用 | `minute=5/15; hour=9-17; day=*; month=*; weekday=1-5` |
| 12 [非阻塞轮询](poll_scheduler.xl) | 在事件循环中查询下一次任务，移除任务后比较空闲和超时 | `next true`、`idle 0 false`、`timeout 0` |
| 13 [复用任务回调](reuse_callback.xl) | 同一个动作注册两个任务，只保留一个，关闭准备对象后等待它执行 | `ticks 1` |

前四课中的时间戳采用 UTC 毫秒。民用时间只描述日历上的年月日与时分秒。把它转换成当地时刻之前，需要先决定怎样处理夏令时造成的重复或消失的时间。第 6、7 课在 `finally` 中关闭游标。
