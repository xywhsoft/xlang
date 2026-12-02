/* 通过本进程的命名管道模拟部分写入；不改磁盘、TCC 或发布 DLL。 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include "libtcc.h"

typedef struct writer_api {
    TCCState* (*create)(void);
    void (*destroy)(TCCState*);
    void (*error)(TCCState*, void*, TCCErrorFunc*);
    int (*options)(TCCState*, const char*);
    int (*type)(TCCState*, int);
    int (*include)(TCCState*, const char*);
    int (*compile)(TCCState*, const char*);
    int (*output)(TCCState*, const char*);
} writer_api;

typedef struct sink {
    HANDLE pipe;
    DWORD size;
    BYTE bytes[512];
} sink;

static DWORD WINAPI read_prefix(void* user)
{
    sink* s = user;
    if (!ConnectNamedPipe(s->pipe, NULL) && GetLastError() != ERROR_PIPE_CONNECTED) return 1;
    while (s->size < sizeof(s->bytes)) {
        DWORD count = 0;
        if (!ReadFile(s->pipe, s->bytes + s->size, sizeof(s->bytes) - s->size, &count, NULL) || count == 0)
            return 2;
        s->size += count;
    }
    /* 只接收 PE 的前缀，随即关闭读取端，让后续写入确定性失败。 */
    return DisconnectNamedPipe(s->pipe) ? 0 : 3;
}

static void compiler_error(void* user, const char* text)
{
    unsigned* count = user;
    ++*count;
    fprintf(stderr, "%s\n", text);
}

static int emit(const writer_api* api, const char* include, const char* path, unsigned* messages)
{
    TCCState* tcc = api->create();
    if (!tcc) return -2;
    int result = -2;
    api->error(tcc, messages, compiler_error);
    if (api->options(tcc, "-nostdlib -Wl,-e,entry") == 0 &&
        api->type(tcc, TCC_OUTPUT_EXE) == 0 && api->include(tcc, include) == 0 &&
        api->compile(tcc, "volatile unsigned char data[2u<<20]={7}; "
                         "void entry(void){data[0] ^= data[sizeof(data)-1];}") == 0)
        result = api->output(tcc, path);
    api->destroy(tcc);
    return result;
}

int main(int argc, char** argv)
{
    if (argc != 4) return 2;
    HMODULE dll = LoadLibraryA(argv[1]);
    if (!dll) return 3;
    writer_api api = {0};
#define BIND(field, type, name) do { \
    FARPROC address = GetProcAddress(dll, name); \
    if (!address) { fprintf(stderr, "missing export %s\n", name); return 3; } \
    union { FARPROC generic; type; } fn = {.generic = address}; \
    api.field = fn.typed; \
} while (0)
    BIND(create, TCCState* (*typed)(void), "tcc_new");
    BIND(destroy, void (*typed)(TCCState*), "tcc_delete");
    BIND(error, void (*typed)(TCCState*, void*, TCCErrorFunc*), "tcc_set_error_func");
    BIND(options, int (*typed)(TCCState*, const char*), "tcc_set_options");
    BIND(type, int (*typed)(TCCState*, int), "tcc_set_output_type");
    BIND(include, int (*typed)(TCCState*, const char*), "tcc_add_include_path");
    BIND(compile, int (*typed)(TCCState*, const char*), "tcc_compile_string");
    BIND(output, int (*typed)(TCCState*, const char*), "tcc_output_file");
#undef BIND
    unsigned messages = 0;
    int control = emit(&api, argv[2], argv[3], &messages);
    WIN32_FILE_ATTRIBUTE_DATA file;
    if (control != 0 || messages || !GetFileAttributesExA(argv[3], GetFileExInfoStandard, &file) ||
        file.nFileSizeHigh != 0 || file.nFileSizeLow <= (2u << 20)) {
        fprintf(stderr, "normal PE control failed: %d\n", control);
        return 4;
    }
    char path[128];
    snprintf(path, sizeof(path), "\\\\.\\pipe\\xlang-pe-short-write-%lu", (unsigned long)GetCurrentProcessId());
    sink s = {0};
    s.pipe = CreateNamedPipeA(path, PIPE_ACCESS_INBOUND | FILE_FLAG_FIRST_PIPE_INSTANCE,
        PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT | PIPE_REJECT_REMOTE_CLIENTS, 1, 4096, 4096, 0, NULL);
    if (s.pipe == INVALID_HANDLE_VALUE) return 5;
    HANDLE reader = CreateThread(NULL, 0, read_prefix, &s, 0, NULL);
    if (!reader) { CloseHandle(s.pipe); return 5; }
    int interrupted = emit(&api, argv[2], path, &messages);
    if (WaitForSingleObject(reader, 2000) != WAIT_OBJECT_0) {
        CancelSynchronousIo(reader);
        if (WaitForSingleObject(reader, 2000) != WAIT_OBJECT_0) return 5;
    }
    DWORD reader_status = 1;
    GetExitCodeThread(reader, &reader_status);
    CloseHandle(reader);
    CloseHandle(s.pipe);
    FreeLibrary(dll);
    if (reader_status || s.size != sizeof(s.bytes) || s.bytes[0] != 'M' || s.bytes[1] != 'Z' ||
        interrupted == -2) {
        fprintf(stderr, "short-write fixture not reached: reader=%lu read=%lu result=%d\n",
            (unsigned long)reader_status, (unsigned long)s.size, interrupted);
        return 6;
    }
    printf("normal bytes=%lu; received before disconnect=%lu; tcc_output_file=%d; diagnostics=%u\n",
        (unsigned long)file.nFileSizeLow, (unsigned long)s.size, interrupted, messages);
    return interrupted == 0 ? 1 : 0;
}
