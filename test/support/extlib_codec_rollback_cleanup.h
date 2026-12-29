/* 仅清理回滚测试在独占目录下生成的文件，保留失败结果。 */
#ifndef EXTLIB_CODEC_ROLLBACK_CLEANUP_H
#define EXTLIB_CODEC_ROLLBACK_CLEANUP_H

static void rollback_remove_outputs(cstr directory, cstr prefix, cstr packed)
{
    xdir files = xrtDirOpen(directory, 0);
    xdirentry entry;
    if (!files) return;
    while (xrtDirNext(files, &entry) == XDIR_NEXT_ITEM) {
        cstr name = entry.Name.Data;
        bool temporary = !strncmp(name, prefix, strlen(prefix));
        bool fixture = packed ? (!strcmp(name, "source.bin") || !strcmp(name, packed) ||
                                  !strcmp(name, "warmup")) : !strcmp(name, "target");
        if (!temporary && !fixture) continue;
        str path = xrtPathJoin(directory, name);
        if (!path) continue;
        if (!packed && fixture && xrtDirExists(path)) (void)xrtDirRemove(path);
        else (void)xrtFileDelete(path);
        xrtFree(path);
    }
    (void)xrtDirClose(files);
}

static void rollback_cleanup_failure(cstr root, cstr prefix, cstr packed)
{
    xdir cases;
    xdirentry entry;
    if (!root) return;
    xrtMemDebugFailClear();
    cases = xrtDirOpen(root, 0);
    if (cases) {
        while (xrtDirNext(cases, &entry) == XDIR_NEXT_ITEM) {
            xfileinfo info;
            if (strncmp(entry.Name.Data, "case-", 5)) continue;
            str path = xrtPathJoin(root, entry.Name.Data);
            if (!path) continue;
            if (xrtPathStat(path, false, &info) && info.Type == XFILE_TYPE_DIRECTORY) {
                rollback_remove_outputs(path, prefix, NULL);
                (void)xrtDirRemove(path);
            }
            xrtFree(path);
        }
        (void)xrtDirClose(cases);
    }
    rollback_remove_outputs(root, prefix, packed);
    if (!xrtDirRemove(root)) fprintf(stderr, "rollback fixture cleanup failed: %s\n", root);
}
#endif
