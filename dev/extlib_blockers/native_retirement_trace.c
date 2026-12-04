#include <stdio.h>
#include <stdlib.h>

static int live;

void *retirement_probe_create(void)
{
    if (live != 0) abort();
    live = 1;
    puts("create");
    return &live;
}

void retirement_probe_use(void *handle)
{
    if (handle != &live || live != 1) abort();
    puts("body");
}

void retirement_probe_destroy(void *handle)
{
    /* 无堆、文件、扩展库或线程；进入 C 析构与否从输出直接判断。 */
    if (handle != &live || live != 1) abort();
    live = 0;
    puts("destroy");
}
