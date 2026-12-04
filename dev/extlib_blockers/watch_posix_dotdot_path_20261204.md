# watch POSIX 路径解析与目录项元数据

2026-12-04：Linux 发布版用真实文件复现，同时通过不含扩展库代码的 C
对照定位。XRT 单头
SHA-256 为 `4947fa622f8932488dc1c6d15da153af7650f801ac6f1e0780814128fa94005e`。
这个夹具只使用私有临时目录，不依赖权限设置、竞态或特定用户。

监视路径包含目录符号链接再接 `..` 时，`watch.add` 的 `xrtPathAbs`
词法归一化会绑定到另一个对象。即使向 `xrtDirOpen` 传原路径，
当前 POSIX 的 `XDIR_STAT` 也会用 `xrtPathJoin` 重建子项路径，名称来自
正确目录，元数据却可能来自另一个同名项。实测输出
`literal=11 absolute=2 directory=2`；原路径指向 11 字节。
此问题是路径语义差异，独立于现有顶层 AOT 退役 M2。未修改包、XRT 或主线。

## 最小对照

在独占临时目录设置夹具：

```sh
mkdir -p source/watched real/inside real/watched
ln -s ../real/inside source/link
printf xx > source/watched/common.txt
printf abcdefghijk > real/watched/common.txt
gcc -D_GNU_SOURCE -std=c11 -O2 -Wall -Wextra -Werror -I"$XLANG_ROOT/lib/xrt" dir-dotdot.c -lm -ldl -o repro
./repro
```

```c
#define XRT_MODULE_DIR
#define XRT_MODULE_PATH
#define XRT_IMPLEMENTATION
#include "xrt.h"
#include <stdio.h>

int main(void)
{
    const char* path = "source/link/../watched";
    const char* file = "source/link/../watched/common.txt";
    xfileinfo actual, folded;
    xdirentry entry;
    char* absolute = xrtPathAbs(file);
    xdir dir = xrtDirOpen(path, XDIR_STAT);
    if (!absolute || !dir || !xrtPathStat(file, true, &actual) ||
        !xrtPathStat(absolute, true, &folded) ||
        xrtDirNext(dir, &entry) != XDIR_NEXT_ITEM) return 2;
    printf("literal=%llu absolute=%llu directory=%llu\n",
        (unsigned long long)actual.Size, (unsigned long long)folded.Size,
        (unsigned long long)entry.Info.Size);
    xrtDirClose(dir);
    xrtFree(absolute);
    return 0;
}
```

其中 `XLANG_ROOT` 指向 xlang 仓库。相同目录夹具中，用已导入
`watch` 的 Linux 发布版运行下列脚本，会漏掉实际目标上的写入，
却为另一个文件的写入发出 `MODIFIED:source/link/../watched/common.txt`。
测试在 Linux 原生文件系统，不是在 Windows 挂载盘上。

```xlang
import watch

func main(...) as int
    string name = "source/link/../watched/common.txt"
    auto watcher = watch.create()
    assert watcher.add(name) == 0
    assert watcher.poll() == ""
    assert file.writeText("real/watched/common.txt", "correct file changed")
    string realEvent = watcher.poll()
    assert file.writeText("source/watched/common.txt", "decoy changed")
    string wrongEvent = watcher.poll()
    println("real target: [" + realEvent + "]")
    println("decoy: [" + wrongEvent + "]")
    return 0
end
```

## 修复建议

先在 XRT 修复 POSIX 枚举：从已打开的目录句柄查询同一个子项，例如
使用 `fstatat(dirfd(...), name, ...)`，保留 `XDIR_FOLLOW_LINKS` 语义和
原生错误。不要顺带改变公开的词法路径工具。修复后，`watch.add` 应
把相对路径绑定到当前目录但不折叠片段，绝对路径保留原拼写。不要改用
`realpath` 替代：待创建路径必须可监视，而且应跟随符号链接后来改指的目标。

建议补相对/绝对、文件/目录、目标初始存在/缺失、改变工作目录、链接改指
和同名不同元数据对照；另外验证目录用与不用跟随标志都按正确目录句柄查询。
