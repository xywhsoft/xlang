# git 2.3.0

通过本机 Git 操作可信的本地工作树。支持初始化、状态、暂存、差异、提交、创建分支、查询历史、浏览提交目录、统计两个版本间的变更、比较提交历史和追踪文本行的来源。使用 xlang 的 `process.cmd` 直接传入参数，路径和提交内容不经过 shell。仓库操作需要 PATH 中可找到支持 `--initial-branch` 和 `--end-of-options` 的 Git。对象 ID 函数和枚举不启动子进程。

## 读取历史

```xl
import git

func main(...) as int
    auto repo = git.Repository(".")
    println(repo.branch())
    for item in repo.history(5)
        println(item.id + " " + item.subject)
    end
    return 0
end
```

[只读范例](examples/history.xl)无参数时打印 `tea` 的 blob ID。传入工作树根路径后打印当前分支和最新提交标题。还可给出相对文件路径，按 UTF-8 打印最近一次提交里的正文。

## 查询每一行的来源

[逐行查询范例](examples/annotate.xl)接收工作树根目录、相对文件名和可选提交，打印前 20 行的行号、提交 ID、作者和内容。下面查询第 30 行起的 10 行，忽略纯空白差异。

```xl
import git

auto repo = git.Repository(".")
string tip = repo.resolve("HEAD")
for item in repo.blame("README.md",tip,start=30,limit=10,ignoreWhitespace=true)
    println(item.line, item.author, item.id, item.filename, item.originalLine, item.text)
end
```

- `blame(filename, revision="HEAD", start=1, limit=1000, ignoreWhitespace=false)` 返回 `BlameLine` 数组。查询指定提交中的 UTF-8 文本，不包含暂存和工作树改动。多次分页时可传同一个提交 ID 固定版本。
- `line` 是查询文件中的行号，`originalLine` 和 `filename` 是来源提交中的行号和文件名。行号从 1 开始。Git 识别到整份文件改名时会返回旧路径。每项还提供 `id`、`author`、`email`、`timestamp` 和 `subject`。来源判定使用 [git blame](https://git-scm.com/docs/git-blame)，可选忽略空白变化。
- `text` 去掉行尾 LF，保留缩进、尾随空格以及 CRLF 中的 CR。查询空文件第一页返回空数组。到达文件末尾时返回实际剩余行数，起始行超出文件范围或找不到文件时抛出 `RuntimeError`。每次可请求 1 到 10000 行，末行不得超过 2147483647。

## 按文件查询和比较历史

[提交历史范例](examples/revisions.xl)接收仓库根目录和两个提交，输出双方独有的提交数、最佳共同祖先和右侧第一父链最近的三次提交。可选第四个参数将结果写入文件。下面的代码固定查询起点，再分页读取改名之前的记录。

```xl
import git

auto repo = git.Repository(".")
string tip = repo.resolve("HEAD")
for item in repo.history(10, tip, skip=10, paths=["README.md"], follow=true)
    println(item.id + " " + item.subject)
end
```

- `history(limit=50, revision="HEAD", skip=0, paths=null, follow=false, firstParent=false)` 保留原有的前两个参数。skip 跳过匹配结果中的前几项，范围为 0 到 2147483647。paths 接收非空的仓库相对路径列表，文件名中的方括号按原字符匹配。省略时查询全部路径。默认不跟随重命名。
- `follow=true` 需要指定一个文件，能否识别旧名取决于 Git 的重命名判断。为避免跳过改名记录，追踪时从查询起点读取到当前页末尾，skip 加 limit 不得超过 2147483647。查询很深的页可能触及输出上限。合并历史中的路径筛选遵循 Git 的历史简化规则。`firstParent=true` 对合并提交只沿第一父提交继续查询。
- `divergence(left, right)` 只读取本地可达的提交。返回的 `leftOnly` 和 `rightOnly` 分别表示只在对应一侧可达的提交数。`bases` 列出所有最佳共同祖先的完整 ID，交叉合并时可能有多个，不保证顺序。没有共同祖先时数组为空。浅克隆的结论受本地历史深度限制。

## 比较两个版本

[只读比较范例](examples/changes.xl)接收工作树根、起始提交和目标提交。可传第四个参数把汇总写入指定文件，不传时打印到终端。在已有两个提交的仓库中，可以传入 `.`、`HEAD~1`、`HEAD`。读取历史不切换分支，也不会将文件检出到磁盘。

```xl
auto repo = git.Repository(".")
for entry in repo.tree("src", recursive=true)
    println(entry.mode + " " + entry.id + " " + entry.filename)
end
for item in repo.diffStats("HEAD~1", paths=["src"])
    if item.binary
        println(item.filename + " 二进制")
    else
        println(item.filename + " +" + string(item.added) + " -" + string(item.removed))
    end
end
```

- `tree(directory="", revision="HEAD", recursive=false)` 读取一个提交的根目录或指定子目录。返回 `TreeEntry` 数组，包含从工作树根算起的 `filename`、六位八进制文本 `mode`、对象类型 `kind` 和完整对象 ID `id`。递归时展开子目录，保留文件和子模块条目。尚未提交时默认返回空数组。
- `diffStats(before, after="HEAD", paths=null)` 比较两个提交的快照，忽略工作区和暂存区。每条 `DiffStat` 含 `filename`、`original`、`binary`、`added` 和 `removed`。Git 以 50% 相似度探测重命名，只有识别为重命名时才填写原路径。二进制变更的两个行数均为 -1。路径过滤使用字面名称，过滤掉原路径可能使重命名显示为新增。
- 以上接口用 NUL 划分记录，保留 UTF-8 路径中的空格、制表符和换行。适用于 SHA-1 和 SHA-256 仓库。需要一致快照时先用 `resolve` 固定目标提交，再按该 ID 查询。

## 写入和读取

[完整用例](test/repository.xl) 在临时目录演示二进制文件的添加、分支和重命名。

- `git.init(directory, branch="main")` 要求目录已存在且没有 Git 元数据。打开现有仓库使用 `git.Repository(directory)`。只接受工作树根，支持 `.git` 文件形式的关联工作树。不会向上自动选择父仓库。
- `directory()` 返回绝对路径。`branch()` 在分离 HEAD 时返回空字符串。`head()` 在未提交时返回空字符串。`resolve(revision)` 返回完整提交 ID，`createBranch(name, revision="HEAD")` 只创建引用，保留当前分支。
- `status()` 返回 `Change` 列表，每项含 `indexStatus`、`workStatus`、`filename` 和 `original`。使用 [Git porcelain v1 的 NUL 分隔格式](https://git-scm.com/docs/git-status)，重命名时 `filename` 是新路径。路径须可用 UTF-8 表示。
- `stage(["记录.txt", "data.bin"])` 按字面路径执行 git add。路径从工作树根算起，分隔符为正斜线，不支持通配符展开、绝对路径、父目录段和 .git 段。选择目录会暂存其下全部匹配变更。重命名时同时传入旧路径和新路径。`diff()` 返回未暂存补丁，`diff(true)` 返回已暂存补丁，结果均为 bytes。
- `commit(message, author, email)` 提交当前索引内的全部变更，使用给定姓名和邮箱，返回新 HEAD。请先检查暂存区。同一工作树的写入应串行进行。Git 原有的配置、过滤器和钩子仍可能生效。
- `history(limit=50, revision="HEAD")` 返回最近 1 到 10000 条提交。每项含完整 `id`、父提交列表 `parents`、作者 `author`、`email`、时间戳 `timestamp` 和标题 `subject`。未提交的默认分支返回空数组。`readFile(filename, revision="HEAD")` 返回指定提交的原始文件字节。
- 参数错误抛出 `ValueError`，Git 失败、超时或输出截断抛出 `RuntimeError`。每个子进程限时 30 秒，标准输出和错误上限分别为 64 MiB 和 1 MiB。写入失败后可通过状态和历史核对结果。暂不封装远程同步、合并、回退和裸仓库。

## 兼容性

保留原有 7 个枚举函数和 `hashObject(text)` 的调用方式。1.0.0 的演示指纹不符合 Git 的对象格式。2.0.0 的 `hashObject(text)` 使用 UTF-8 字节，`blobId(bytes)` 接受任意二进制内容，两者都返回与 SHA-1 仓库中 [git hash-object --stdin](https://git-scm.com/docs/git-hash-object) 一致的 40 位 ID。旧指纹需用原始内容重新计算。仓库查询直接使用 Git 返回的完整 ID，也能读取 SHA-256 仓库。

## 验证

在仓库根目录使用 Python 3.12 以上和支持 SHA-256 仓库的 Git 执行。

```powershell
python -B tools/core_package_store.py --store D:/xlang-dev-materials/core-extlibs/packages --check git
```

在外部工作目录中隔离 Git 配置和索引，解包后运行静态检查、JIT 和 AOT。用 Git CLI 在隔离的 SHA-256 仓库中创建不检出的快照和合并提交，检查嵌套目录、可执行模式、特殊文件名、二进制及文本变更和重命名统计。[历史测试](test/graph.xl)核对分页、字面路径、追踪改名、第一父链、无共同祖先和多个共同祖先。[逐行来源测试](test/line_origins.xl)核对改名前的路径、行号移动、带引号和制表符的文件名、空文件、空白变化及行尾字节。对 xlang 创建的 SHA-1 仓库运行 `git fsck --strict`，并用 Python 解压核对提交、目录树与二进制对象。验证器也会在找到 1.0.0 运行包时单独验证旧课例。最后重新构建并比较归档，自动回收验证目录。
