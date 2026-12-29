# 表镜 · SQLite 桌面工具

表镜用 xlang、XUI、SQLite 和 CSV 实现。可以打开本地数据库，查看表和视图，运行 SQL，核对事务，再导出结果。首次启动使用内存中的示例库存，关窗后清空。

## 启动

在 xlang 仓库根目录使用 Windows x64 SDK 0.8.0。需要使用 XUI 直连 XGE 的配套扩展包。可以在 IDE 打开 [dbdesk.xlp](dbdesk.xlp)，或直接执行以下命令。

```powershell
$xl = ".\release\win_x64\xl.exe"
& $xl run .\examples\showcase\dbdesk\dbdesk.xlp
```

追加 `-- "D:\data\book.sqlite"` 可直接以只读方式打开已有文件。独立 EXE 接受同一个文件路径，无需 `--`。通过「打开数据库」选择已有库，通过「新建」创建可写的空库。

## 试一笔更改

1. 点选「待补货」，可以看到两条记录。点击「查看表结构」显示字段类型、默认值、非空与主键标志。
2. 在 SQL 编辑器输入 `UPDATE 库存 SET 数量 = 0 WHERE 编号 = 101`，点击「暂存写入」。待补货视图将多出一条记录。外部数据库需先点击「启用写入」。
3. 输入 `SELECT * FROM 库存 WHERE 数量 < 10 ORDER BY 编号`，按 F5 或点击「运行查询」。每页显示 100 行，点击单元格能在窗口底部查看内容。
4. 点「撤销」后，待补货视图恢复到两条。点「提交」会保存当前事务。待提交期间无法切换数据库或再暂存一条写入。关窗会回滚未提交的更改。

## 跨页搜索

在翻页按钮旁输入「纸品」并点「筛选」，示例库存将显示 3 行。搜索对当前已运行查询的全部行生效，按单元格的显示文本匹配，英文忽略大小写，百分号和下划线按普通字符处理。可在结果中查找 NULL 和十六进制表示的二进制值。点「清除」回到未筛选的第一页。另选表或成功运行新查询也会重置条件。

筛选生效时，点「导出筛选结果」可保存全部匹配行。修改搜索框后需要再点一次「筛选」才会改变导出范围。筛选需要顺序读取结果，数据较多时建议先在 SQL 中缩小查询范围。Windows x64 回归从 203 行中筛出 111 行，确认第二页 11 行、导出 111 行，并验证空结果和清除操作。

## 导入和导出

点击「导出全部结果」，指定一个新 CSV 文件，导出的范围为重新执行当前结果所用查询的全部行。编辑器中尚未运行的改动不会影响导出。需要稳定分页顺序时，请在 SQL 中指定唯一排序键。

在底部输入新表名「库存副本」，点「导入 CSV」，选择刚才的文件，核对预览后提交。导入要求 UTF-8 表头和等宽记录，限制 16 MiB、10 万条数据。所有列建为 TEXT，保留前导零。表名和列名按 SQLite 标识符转义，数据使用参数绑定。出现重复列名或行宽错误时整批回滚。新建库和导出都拒绝覆盖现有文件。

导出为带 UTF-8 BOM 的显示文本，SQL NULL 输出为 `NULL`，BLOB 和不能直接显示的文本输出为 `X'…'` 十六进制。这种 CSV 适合交换显示值，不能还原列类型和约束。使用表格软件打开来自外部的 CSV 时请按文本导入。

## 为其他程序导出 JSON Lines

在导出窗口把文件名改成 result.jsonl。首行是含 columns 数组的 JSON 对象，后续每行是一个按列顺序排列的显示值数组。按行解析即可处理重复列名、保留前导零和单元格内换行。无匹配项时只写首行。沿用当前筛选条件和上文的 NULL、BLOB 显示规则。每百行写出一批，发布前失败会清理临时文件。导出不能覆盖已有文件。

## 验证和构建

```powershell
$xl = ".\release\win_x64\xl.exe"
$dir = ".\examples\showcase\dbdesk"
$out = ".\build\showcase\dbdesk"
New-Item -ItemType Directory -Force -Path $out | Out-Null
& $xl run "$dir\check.xl"
& $xl run "$dir\dbdesk.xlp" -- check
& $xl build "$dir\dbdesk.xlp" --cc clang -O0 -o "$out\dbdesk.exe"
& "$out\dbdesk.exe" check
```

[数据回归](check.xl) 创建独立临时目录，验证分页、只读、提交、撤销、关闭回滚、CSV 往返和异常恢复。预期输出 `dbdesk storage OK`。图形检查通过 XGE 离屏渲染 3 帧，使用实际控件和命令处理逻辑，检查筛选、表结构、事务预览、撤销后视图和错误恢复，预期输出 `dbdesk UI OK`。两种检查都应以 0 退出。

本机默认 TCC 静态构建时，XGE 的编译器支持库与 libtcc1.a 重复提供 `__faststorefence`。使用上面的显式 Clang 命令可构建独立应用。TCC 也可以用 `--native-linkage dynamic` 构建，此时运行时的 DLL 搜索路径需包含 `release/win_x64/extlibs/_xge_native/native`。中文字体优先从 SDK 的 data/fonts 目录加载，脱离仓库运行时可在 EXE 旁保留该目录。

## 使用范围

当前支持单个本地 SQLite 连接。查询接受能用作子查询的一条 SELECT、WITH 或 VALUES。暂存接受一条 INSERT、UPDATE、DELETE 或 CREATE TABLE，不支持 RETURNING。数据处理在桌面线程同步执行，复杂查询和大文件传输会占用界面。仅打开自己信任的本地文件并执行已核对的 SQL。

[数据层](desk.xl) 负责语句、事务、连接和文件，[工作区](workspace.xl) 管理控件、选中项和操作，[入口](main.xl) 管理字体、XGE 帧循环和离屏检查。
