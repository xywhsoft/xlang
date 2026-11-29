#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "platform/process.h"
#include <limits.h>
#include <signal.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

enum { INPUT_BYTES = 65536, OUT_BYTES = 70000, ERR_BYTES = 1100000, OUT_LIMIT = 16384, ERR_LIMIT = 1048576 };
static unsigned checks;
static const char sample[] = "参数 and spaces 😀";

#define CHECK(condition) do { \
    ++checks; \
    if(!(condition)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); exit(1); } \
} while(0)

static unsigned char pattern(size_t offset)
{
    return (unsigned char)(offset % 251);
}

static void emitPattern(FILE* target, size_t length)
{
    unsigned char bytes[8192];
    for(size_t offset = 0; offset < length;) {
        size_t count = length - offset;
        if(count > sizeof(bytes)) count = sizeof(bytes);
        for(size_t i = 0; i < count; ++i) bytes[i] = pattern(offset + i);
        CHECK(fwrite(bytes, 1, count, target) == count);
        offset += count;
    }
    CHECK(fflush(target) == 0);
}

static int childMode(const char* mode, const char* argument)
{
    if(!strcmp(mode, "--quiet-exit")) {
        CHECK(close(STDOUT_FILENO) == 0 && close(STDERR_FILENO) == 0);
        usleep(80000);
        return 0;
    }
    if(!strcmp(mode, "--closed-input")) {
        CHECK(close(STDIN_FILENO) == 0);
        CHECK(puts("child-ready") >= 0 && fflush(stdout) == 0);
        sleep(8);
        return 0;
    }
    if(!strcmp(mode, "--echo")) {
        char directory[PATH_MAX];
        CHECK(getcwd(directory, sizeof(directory)) != NULL);
        CHECK(argument && !strcmp(argument, sample));
        const char* value = getenv("XIDE_PROCESS_FIXTURE");
        CHECK(value && !strcmp(value, sample) && !getenv("XIDE_PROCESS_UNSET"));
        fprintf(stderr, "%s\n%s\n", directory, value);
        unsigned char bytes[8192];
        size_t count;
        while((count = fread(bytes, 1, sizeof(bytes), stdin)))
            CHECK(fwrite(bytes, 1, count, stdout) == count);
        CHECK(feof(stdin) && !ferror(stdin) && fflush(stdout) == 0);
        return 0;
    }
    if(!strcmp(mode, "--burst")) {
        emitPattern(stdout, OUT_BYTES);
        emitPattern(stderr, ERR_BYTES);
        return 0;
    }
    if(!strcmp(mode, "--merged")) {
        CHECK(fputs("out\n", stdout) >= 0 && fflush(stdout) == 0);
        CHECK(fputs("err\n", stderr) >= 0 && fflush(stderr) == 0);
        return 7;
    }
    if(!strcmp(mode, "--wait-tree") || !strcmp(mode, "--held-pipe")) {
        int waitTree = !strcmp(mode, "--wait-tree");
        pid_t child = fork();
        CHECK(child >= 0);
        if(child == 0) {
            sleep(waitTree ? 8 : 4);
            _exit(0);
        }
        puts("child-ready");
        CHECK(fflush(stdout) == 0);
        if(waitTree) sleep(8);
        return 0;
    }
    return 2;
}

static xide_process* start(const xide_process_spec* spec)
{
    char error[512];
    xide_process* process = xideProcessStart(spec, error, sizeof(error));
    if(!process) fprintf(stderr, "%s\n", error);
    CHECK(process != NULL && !*error);
    return process;
}

static xide_process_info waitFinished(xide_process* process)
{
    double deadline = xrtTimer() + 10;
    xide_process_info info;
    do {
        xideProcessGetInfo(process, &info);
        if(info.state == XIDE_PROCESS_FINISHED) return info;
        xrtSleep(1);
    } while(xrtTimer() < deadline);
    fprintf(stderr, "state %d, error %s\n", info.state, info.error);
    CHECK(info.state == XIDE_PROCESS_FINISHED);
    return info;
}

static void checkExit(xide_process_info info, int code)
{
    if(info.ioError) fprintf(stderr, "worker error: %s\n", info.error);
    CHECK(info.started && info.id > 0 && !info.ioError && !info.cancelled);
    CHECK(info.exit.Kind == XPROCESS_EXIT_CODE && info.exit.Code == code);
}

static void notice(void* user)
{
    atomic_fetch_add((atomic_uint*)user, 1);
}

static void verifyInput(const char* self, const char* directory)
{
    char argument[sizeof(sample)], value[sizeof(sample)];
    char work[PATH_MAX];
    CHECK(snprintf(work, sizeof(work), "%s", directory) < (int)sizeof(work));
    memcpy(argument, sample, sizeof(sample));
    memcpy(value, sample, sizeof(sample));
    const char* arguments[] = {"--echo", argument};
    CHECK(setenv("XIDE_PROCESS_UNSET", "remove this", 1) == 0);
    const xprocessenv environment[] = {{"XIDE_PROCESS_FIXTURE", value}, {"XIDE_PROCESS_UNSET", NULL}};
    xide_process_spec spec = {.program=self, .directory=work, .arguments=arguments, .argumentCount=2,
        .environment=environment, .environmentCount=2, .interactive=1, .separateStderr=1};
    xide_process* process = start(&spec);
    memset(argument, 'a', sizeof(argument) - 1);
    memset(value, 'b', sizeof(value) - 1);
    work[0] = 'x';

    atomic_uint notices = 0;
    xideProcessSetWake(process, notice, &notices);
    CHECK(atomic_load(&notices) > 0 && xideProcessInputOpen(process));
    unsigned char input[INPUT_BYTES + 1], output[INPUT_BYTES + 1];
    for(size_t i = 0; i < sizeof(input); ++i) input[i] = pattern(i);
    CHECK(!xideProcessWrite(process, input, sizeof(input)));
    CHECK(xideProcessWrite(process, input, INPUT_BYTES));
    xideProcessCloseInput(process);
    CHECK(!xideProcessInputOpen(process) && !xideProcessWrite(process, input, 1));
    xide_process_info info = waitFinished(process);
    checkExit(info, 0);
    CHECK(xideProcessRead(process, output, sizeof(output)) == INPUT_BYTES);
    CHECK(!memcmp(input, output, INPUT_BYTES) && info.droppedBytes == 0);
    char error[PATH_MAX + 70];
    size_t length = xideProcessReadError(process, error, sizeof(error) - 1);
    error[length] = 0;
    char expected[sizeof(error)];
    CHECK(snprintf(expected, sizeof(expected), "%s\n%s\n", directory, sample) < (int)sizeof(expected));
    CHECK(!strcmp(error, expected) && info.stderrDroppedBytes == 0);
    CHECK(atomic_load(&notices) >= 4);
    xideProcessDestroy(process);
    CHECK(unsetenv("XIDE_PROCESS_UNSET") == 0);
}

static void verifyPattern(const unsigned char* bytes, size_t start, size_t count)
{
    for(size_t i = 0; i < count; ++i) {
        if(bytes[i] != pattern(start + i)) {
            fprintf(stderr, "byte %zu in stream differs\n", start + i);
            CHECK(0);
        }
    }
    ++checks;
}

static void verifyLog(const char* path, size_t expected)
{
    FILE* raw = fopen(path, "rb");
    CHECK(raw != NULL);
    unsigned char bytes[16384];
    size_t offset = 0, count;
    while((count = fread(bytes, 1, sizeof(bytes), raw))) {
        verifyPattern(bytes, offset, count);
        offset += count;
    }
    CHECK(offset == expected && feof(raw) && fclose(raw) == 0);
}

static void verifyOutput(const char* self, const char* directory)
{
    char log[PATH_MAX], errorLog[PATH_MAX + 8];
    CHECK(snprintf(log, sizeof(log), "%s/burst.log", directory) < (int)sizeof(log));
    CHECK(snprintf(errorLog, sizeof(errorLog), "%s.stderr", log) < (int)sizeof(errorLog));
    const char* arguments[] = {"--burst"};
    xide_process_spec spec = {.program=self, .arguments=arguments, .argumentCount=1,
        .logPath=log, .separateStderr=1, .stdoutCapacity=OUT_LIMIT};
    xide_process* process = start(&spec);
    xide_process_info info = waitFinished(process);
    checkExit(info, 0);
    CHECK(info.droppedBytes == OUT_BYTES - OUT_LIMIT && info.stderrDroppedBytes == ERR_BYTES - ERR_LIMIT);
    unsigned char bytes[16384];
    CHECK(xideProcessRead(process, bytes, sizeof(bytes)) == OUT_LIMIT);
    verifyPattern(bytes, OUT_BYTES - OUT_LIMIT, OUT_LIMIT);
    size_t count, offset = ERR_BYTES - ERR_LIMIT;
    while((count = xideProcessReadError(process, bytes, sizeof(bytes)))) {
        verifyPattern(bytes, offset, count);
        offset += count;
    }
    CHECK(offset == ERR_BYTES && xideProcessRead(process, bytes, sizeof(bytes)) == 0);
    xideProcessDestroy(process);
    verifyLog(log, OUT_BYTES);
    verifyLog(errorLog, ERR_BYTES);

    arguments[0] = "--merged";
    spec.separateStderr = 0;
    spec.logPath = NULL;
    process = start(&spec);
    checkExit(waitFinished(process), 7);
    CHECK(xideProcessRead(process, bytes, sizeof(bytes)) == 8 && !memcmp(bytes, "out\nerr\n", 8));
    CHECK(xideProcessReadError(process, bytes, sizeof(bytes)) == 0);
    xideProcessDestroy(process);
}

static void waitChildReady(xide_process* process)
{
    char bytes[sizeof("child-ready\n")] = {0};
    size_t used = 0;
    double deadline = xrtTimer() + 5;
    while(used < sizeof(bytes) - 1 && xrtTimer() < deadline) {
        used += xideProcessRead(process, bytes + used, sizeof(bytes) - 1 - used);
        if(used < sizeof(bytes) - 1) xrtSleep(1);
    }
    CHECK(!strcmp(bytes, "child-ready\n"));
}

static void verifyCancellation(const char* self)
{
    const char* arguments[] = {"--wait-tree"};
    xide_process_spec spec = {.program=self, .arguments=arguments, .argumentCount=1, .interactive=1};
    xide_process* process = start(&spec);
    waitChildReady(process);
    unsigned char input[INPUT_BYTES] = {0};
    unsigned accepted = 0;
    double deadline = xrtTimer() + 0.15;
    do {
        if(xideProcessWrite(process, input, sizeof(input))) ++accepted;
        else xrtSleep(1);
    } while(xrtTimer() < deadline);
    CHECK(accepted > 0 && !xideProcessWrite(process, input, sizeof(input)));
    xideProcessCancel(process);
    CHECK(!xideProcessInputOpen(process));
    xide_process_info info = waitFinished(process);
    CHECK(info.started && info.cancelled && !info.ioError);
    CHECK(info.exit.Kind == XPROCESS_EXIT_SIGNAL && info.exit.Signal == SIGKILL && info.exit.Stop == XPROCESS_STOP_KILL_TREE);
    xideProcessDestroy(process);

    arguments[0] = "--held-pipe";
    process = start(&spec);
    info = waitFinished(process);
    CHECK(info.started && !info.cancelled && info.ioError);
    CHECK(info.exit.Kind == XPROCESS_EXIT_CODE && info.exit.Code == 0);
    CHECK(strstr(info.error, "pipes did not close") != NULL && info.durationMs >= 1900);
    xideProcessDestroy(process);

    arguments[0] = "--closed-input";
    process = start(&spec);
    waitChildReady(process);
    CHECK(xideProcessWrite(process, input, 8));
    info = waitFinished(process);
    CHECK(info.started && info.ioError && !info.cancelled && strstr(info.error, "Program input failed"));
    CHECK(info.exit.Kind == XPROCESS_EXIT_SIGNAL && info.exit.Signal == SIGKILL);
    xideProcessDestroy(process);
}

static void verifyExitWake(const char* self)
{
    const char* arguments[] = {"--quiet-exit"};
    xide_process_spec spec = {.program=self, .arguments=arguments, .argumentCount=1, .separateStderr=1};
    for(int i = 0; i < 8; ++i) {
        xide_process* process = start(&spec);
        checkExit(waitFinished(process), 0);
        unsigned char byte;
        CHECK(xideProcessRead(process, &byte, 1) == 0 && xideProcessReadError(process, &byte, 1) == 0);
        xideProcessDestroy(process);
    }
}

static void verifyInvalid(const char* self, const char* directory)
{
    char error[512], missing[PATH_MAX];
    xide_process_spec spec = {.program=self, .stdoutCapacity=16383};
    CHECK(!xideProcessStart(&spec, error, sizeof(error)) && *error);
    CHECK(snprintf(missing, sizeof(missing), "%s/never-created", directory) < (int)sizeof(missing));
    spec.stdoutCapacity = 0;
    spec.program = missing;
    xide_process* process = start(&spec);
    xide_process_info info = waitFinished(process);
    CHECK(!info.started && info.ioError && strstr(info.error, "Unable to start the program"));
    xideProcessDestroy(process);
}

static xvalue* field(const xvalue* object, const char* name)
{
    return xrtValueObjectGet(object, (xstrview){name, strlen(name)});
}

static void verifyCompiler(const char* runtime, const char* directory)
{
    char compiler[PATH_MAX];
    CHECK(snprintf(compiler, sizeof(compiler), "%s/xl", runtime) < (int)sizeof(compiler));
    const char* help[] = {"--help"};
    xide_process_spec spec = {.program=compiler, .directory=directory, .arguments=help, .argumentCount=1};
    xide_process* process = start(&spec);
    checkExit(waitFinished(process), 0);
    char output[65536];
    size_t length = xideProcessRead(process, output, sizeof(output) - 1);
    output[length] = 0;
    CHECK(strstr(output, "--source-report") && strstr(output, "check"));
    xideProcessDestroy(process);

    const char name[] = "源码 😀.xl";
    char file[PATH_MAX];
    CHECK(snprintf(file, sizeof(file), "%s/%s", directory, name) < (int)sizeof(file));
    const char* arguments[] = {"check", name, "--json", "--source-report"};
    spec.arguments = arguments;
    spec.argumentCount = 4;
    spec.separateStderr = 1;
    for(int valid = 1; valid >= 0; --valid) {
        FILE* source = fopen(file, "wb");
        CHECK(source != NULL);
        const char* body = valid ? "func main(...) as int\n return 0\nend\n" : "func main(...) as int\n return MissingIdentifier\nend\n";
        CHECK(fputs(body, source) >= 0 && fclose(source) == 0);
        process = start(&spec);
        xide_process_info info = waitFinished(process);
        if(valid) checkExit(info, 0);
        else CHECK(info.started && !info.ioError && info.exit.Kind == XPROCESS_EXIT_CODE && info.exit.Code != 0);
        length = xideProcessRead(process, output, sizeof(output) - 1);
        xideProcessDestroy(process);
        xvalue* report = xrtJsonParse((xstrview){output, length});
        bool okay = false;
        CHECK(report && xrtValueGetBool(field(report, "ok"), &okay) && okay == (valid != 0));
        xvalue* sourceReport = field(report, "sourceReport");
        CHECK(sourceReport && xrtValueGetBool(field(sourceReport, "complete"), &okay) && okay);
        xvalue* entry = xrtValueArrayGet(field(sourceReport, "files"), 0);
        xstrview path;
        CHECK(entry && xrtValueGetString(field(entry, "path"), &path));
        CHECK(path.Size == strlen(file) && !memcmp(path.Data, file, path.Size));
        xvalue* diagnostics = field(report, "diagnostics");
        CHECK(xrtValueType(diagnostics) == XVALUE_ARRAY);
        CHECK((xrtValueArrayGet(diagnostics, 0) != NULL) == !valid);
        xrtValueRelease(report);
    }
}

int main(int argc, char** argv)
{
    if(argc >= 2 && argv[1][0] == '-') return childMode(argv[1], argc >= 3 ? argv[2] : NULL);
    CHECK(argc == 3 && argv[0][0] == '/' && argv[1][0] == '/' && argv[2][0] == '/');
    verifyInvalid(argv[0], argv[2]);
    verifyInput(argv[0], argv[2]);
    verifyOutput(argv[0], argv[2]);
    verifyCancellation(argv[0]);
    verifyExitWake(argv[0]);
    verifyCompiler(argv[1], argv[2]);
    printf("Linux process adapter passed %u checks, including real xl help and source reports\n", checks);
    return 0;
}
