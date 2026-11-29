#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "services/toolchain.h"
#include "platform/path.h"
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static unsigned checks;
static const char help[] =
    "Compiler help\n"
    "  xl build <file.xl> -o out --linking ignored\n"
    "  xl run <file.xl> --link ignored\n"
    "  xl check <file.xl> [--json [--source-report]]\n";

#define CHECK(value) do { \
    ++checks; \
    if(!(value)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #value); exit(1); } \
} while(0)

static void joined(char path[PATH_MAX], const char* parent, const char* child)
{
    int count = snprintf(path, PATH_MAX, "%s/%s", parent, child);
    CHECK(count > 0 && count < PATH_MAX);
}

static void put(const char* path, const char* text)
{
    CHECK(xrtFileWriteAtomic(path, (xbytesview){(const unsigned char*)text, strlen(text)}));
}

static int fakeCompiler(void)
{
    size_t length = 0;
    char* mode = (char*)xrtFileReadAllLimit("query-mode", 32, &length);
    if(mode && !strcmp(mode, "wait")) {
        put("query-started", "yes");
        sleep(8);
    } else if(mode && !strcmp(mode, "replace")) {
        put("runtime.so", "changed during compiler execution");
    } else if(mode && !strcmp(mode, "large")) {
        for(size_t i = 0; i < 65536; ++i) CHECK(putchar('a') != EOF);
        xrtFree(mode);
        return 0;
    }
    xrtFree(mode);
    CHECK(fputs(help, stdout) >= 0 && fflush(stdout) == 0);
    return 0;
}

static void verifyParser(void)
{
    uint32_t c = 0, o = 0;
    xide_model_error error = {0};
    uint32_t commands = XIDE_TOOL_BUILD | XIDE_TOOL_RUN | XIDE_TOOL_CHECK;
    uint32_t options = XIDE_TOOL_OUTPUT | XIDE_TOOL_CHECK_JSON | XIDE_TOOL_CHECK_SOURCE_REPORT;
    CHECK(xideToolchainParseHelp(help, sizeof(help) - 1, &c, &o, &error));
    CHECK(c == commands && o == options);
    CHECK(!xideToolchainParseHelp("\xff", 1, &c, &o, &error) && c == commands && o == options);
    CHECK(!xideToolchainParseHelp("a\0b", 3, &c, &o, &error) && strstr(error.message, "NUL"));
    CHECK(xideToolchainParseHelp("普通帮助\n", strlen("普通帮助\n"), &c, &o, &error) && !c && !o);
}

static void verifySnapshots(const char* directory)
{
    char source[PATH_MAX], symbolic[PATH_MAX], hardlink[PATH_MAX], invalid[PATH_MAX];
    joined(source, directory, "快照.bin");
    joined(symbolic, directory, "symbolic");
    joined(hardlink, directory, "hardlink");
    joined(invalid, directory, "non-regular");
    put(source, "abc");
    CHECK(chmod(source, 0444) == 0);
    CHECK(symlink(source, symbolic) == 0 && link(source, hardlink) == 0);

    xide_file_snapshot first, next;
    xide_model_error error;
    CHECK(xideFileSnapshotInspect(source, &first, &error));
    CHECK(first.length == 3 && first.index != 0 && first.lastChange != 0);
    static const unsigned char digest[] = {
        0xba, 0x78, 0x16, 0xbf, 0x8f, 0x01, 0xcf, 0xea, 0x41, 0x41, 0x40, 0xde, 0x5d, 0xae, 0x22, 0x23,
        0xb0, 0x03, 0x61, 0xa3, 0x96, 0x17, 0x7a, 0x9c, 0xb4, 0x10, 0xff, 0x61, 0xf2, 0x00, 0x15, 0xad,
    };
    CHECK(!memcmp(first.sha256, digest, sizeof(digest)));
    CHECK(xideFileSnapshotInspect(symbolic, &next, &error) && xideFileSnapshotEqual(&first, &next));
    CHECK(xideFileSnapshotInspect(hardlink, &next, &error) && xideFileSnapshotEqual(&first, &next));

    struct stat meta;
    CHECK(stat(source, &meta) == 0);
    CHECK(chmod(source, 0644) == 0);
    int fd = open(source, O_WRONLY | O_CLOEXEC);
    CHECK(fd >= 0 && write(fd, "xyz", 3) == 3 && close(fd) == 0);
    CHECK(chmod(source, 0444) == 0);
    struct timespec times[] = {meta.st_atim, meta.st_mtim};
    CHECK(utimensat(AT_FDCWD, source, times, 0) == 0);
    CHECK(xideFileSnapshotInspect(source, &next, &error));
    CHECK(next.lastWrite == first.lastWrite && next.volume == first.volume && next.index == first.index);
    CHECK(memcmp(next.sha256, first.sha256, sizeof(next.sha256)) && !xideFileSnapshotEqual(&first, &next));

    CHECK(mkfifo(invalid, 0600) == 0);
    CHECK(!xideFileSnapshotInspect(invalid, &next, &error) && error.code == XIDE_MODEL_INVALID);
    CHECK(!xideFileSnapshotInspect(directory, &next, &error) && error.code == XIDE_MODEL_INVALID);
    CHECK(unlink(invalid) == 0);
    put(invalid, "");
    CHECK(truncate(invalid, (off_t)512 * 1024 * 1024 + 1) == 0);
    CHECK(!xideFileSnapshotInspect(invalid, &next, &error) && strstr(error.message, "512 MiB"));
}

static enum xide_toolchain_request_state waitForQuery(xide_toolchain_request* request, char* error, size_t capacity)
{
    double deadline = xrtTimer() + 20;
    while(!xideToolchainRequestStopped(request) && xrtTimer() < deadline) xrtSleep(10);
    CHECK(xideToolchainRequestStopped(request));
    return xideToolchainRequestState(request, error, capacity);
}

static xide_toolchain_request* beginQuery(xide_toolchains* cache, const char* compiler, const char* cwd, int force)
{
    xide_model_error error;
    xide_toolchain_request* request = xideToolchainRequest(cache, compiler, cwd, force, &error);
    if(!request) fprintf(stderr, "%s\n", error.message);
    CHECK(request);
    return request;
}

static void ready(xide_toolchains* cache, const char* compiler, const char* cwd, int force, xide_toolchain_profile* profile)
{
    xide_toolchain_request* request = beginQuery(cache, compiler, cwd, force);
    char error[512];
    enum xide_toolchain_request_state state = waitForQuery(request, error, sizeof(error));
    if(state != XIDE_TOOL_QUERY_READY) fprintf(stderr, "%s\n", error);
    CHECK(state == XIDE_TOOL_QUERY_READY && xideToolchainRequestResult(request, profile));
    xideToolchainRequestDestroy(request);
}

static void fails(xide_toolchains* cache, const char* compiler, const char* cwd, const char* message)
{
    xide_toolchain_request* request = beginQuery(cache, compiler, cwd, 1);
    char error[512];
    enum xide_toolchain_request_state state = waitForQuery(request, error, sizeof(error));
    if(state != XIDE_TOOL_QUERY_FAILED || !strstr(error, message)) fprintf(stderr, "%s\n", error);
    CHECK(state == XIDE_TOOL_QUERY_FAILED && strstr(error, message));
    xideToolchainRequestDestroy(request);
}

static void verifyFixture(const char* self, const char* cwd)
{
    char compiler[PATH_MAX], frontend[PATH_MAX], runtime[PATH_MAX], target[PATH_MAX], mode[PATH_MAX], started[PATH_MAX];
    joined(compiler, cwd, "xl");
    joined(frontend, cwd, "libxlc.so");
    joined(runtime, cwd, "libxl.so");
    joined(target, cwd, "runtime.so");
    joined(mode, cwd, "query-mode");
    joined(started, cwd, "query-started");
    CHECK(xrtFileCopy(self, compiler, false) && chmod(compiler, 0700) == 0);

    xide_toolchains* cache = xideToolchainsCreate();
    xide_toolchain_profile profile = {0};
    xide_model_error error;
    CHECK(cache);
    ready(cache, compiler, cwd, 0, &profile);
    CHECK(!profile.cached && profile.stamp.present[0] && !profile.stamp.present[1] && !profile.stamp.present[2]);
    ready(cache, compiler, cwd, 0, &profile);
    CHECK(profile.cached);
    ready(cache, compiler, cwd, 1, &profile);
    CHECK(!profile.cached);

    put(frontend, "frontend");
    CHECK(!xideToolchainValidate(compiler, &profile.stamp, &error) && strstr(error.message, "changed"));
    put(target, "original runtime");
    CHECK(symlink("runtime.so", runtime) == 0);
    ready(cache, compiler, cwd, 0, &profile);
    CHECK(!profile.cached && profile.stamp.present[0] && profile.stamp.present[1] && profile.stamp.present[2]);
    CHECK(xideToolchainValidate(compiler, &profile.stamp, &error));

    put(mode, "replace");
    fails(cache, compiler, cwd, "changed");
    CHECK(!xideToolchainValidate(compiler, &profile.stamp, &error));
    put(mode, "large");
    fails(cache, compiler, cwd, "64 KiB");
    CHECK(unlink(runtime) == 0 && symlink("absent.so", runtime) == 0);
    fails(cache, compiler, cwd, "snapshot");
    CHECK(unlink(runtime) == 0);

    put(mode, "wait");
    xide_toolchain_request* request = beginQuery(cache, compiler, cwd, 1);
    double deadline = xrtTimer() + 5;
    while(access(started, F_OK) != 0 && xrtTimer() < deadline) xrtSleep(10);
    CHECK(access(started, F_OK) == 0);
    uint64_t hold = xideToolchainsSuspend(cache, &error);
    CHECK(hold && xideToolchainsSourceLeaseCurrent(cache, hold) && !xideToolchainsSuspended(cache, hold));
    CHECK(!xideToolchainRequest(cache, compiler, cwd, 0, &error) && strstr(error.message, "suspended"));
    double cancelled = xrtTimer();
    xideToolchainRequestCancel(request);
    CHECK(waitForQuery(request, NULL, 0) == XIDE_TOOL_QUERY_CANCELLED && xrtTimer() - cancelled < 3);
    CHECK(xideToolchainsSuspended(cache, hold) && xideToolchainsResume(cache, hold, &error));
    xideToolchainRequestDestroy(request);
    xideToolchainProfileClear(&profile);
    xideToolchainsDestroy(cache);
}

static void verifyBundled(const char* runtime, const char* cwd)
{
    char compiler[PATH_MAX], alias[PATH_MAX];
    joined(compiler, runtime, "xl");
    xide_toolchains* cache = xideToolchainsCreate();
    xide_toolchain_profile initial = {0}, cached = {0};
    CHECK(cache);
    ready(cache, compiler, cwd, 1, &initial);
    const uint32_t needed = XIDE_TOOL_CHECK_JSON | XIDE_TOOL_CHECK_OVERLAY | XIDE_TOOL_CHECK_SOURCE_REPORT |
                            XIDE_TOOL_CHECK_SEMANTIC_INDEX | XIDE_TOOL_CHECK_COMPLETION;
    CHECK((initial.commands & XIDE_TOOL_CHECK) && (initial.options & needed) == needed);
    CHECK(initial.observedAt > 0 && !initial.cached && !*initial.fileVersion);
    CHECK(initial.stamp.present[0] && initial.stamp.present[1] && initial.stamp.present[2]);
    ready(cache, compiler, cwd, 0, &cached);
    CHECK(cached.cached && cached.observedAt == initial.observedAt && !strcmp(cached.help, initial.help));
    CHECK(xideToolchainStampEqual(&cached.stamp, &initial.stamp));
    joined(alias, cwd, "bundled-xl");
    CHECK(symlink(compiler, alias) == 0);
    xide_toolchain_stamp aliasStamp = {0};
    xide_model_error error;
    CHECK(xideToolchainCapture(alias, &aliasStamp, &error) && xideToolchainStampEqual(&aliasStamp, &initial.stamp));
    printf("bundled compiler probe and guarded cache lookup: %llu ms / %llu ms\n",
           (unsigned long long)initial.durationMs, (unsigned long long)cached.durationMs);
    xideToolchainProfileClear(&cached);
    xideToolchainProfileClear(&initial);
    xideToolchainsDestroy(cache);
}

int main(int argc, char** argv)
{
    if(argc == 2 && !strcmp(argv[1], "--help")) return fakeCompiler();
    CHECK(argc == 3 && argv[0][0] == '/' && argv[1][0] == '/' && argv[2][0] == '/');
    verifyParser();
    verifySnapshots(argv[2]);
    verifyFixture(argv[0], argv[2]);
    verifyBundled(argv[1], argv[2]);
    printf("Linux toolchain probe passed %u checks\n", checks);
    return 0;
}
