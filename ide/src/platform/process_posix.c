#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "platform/process.h"
#include "platform/file_io.h"
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/eventfd.h>
#include <sys/socket.h>
#include <unistd.h>

#define OUTPUT_LIMIT (1024u * 1024u)
#define INPUT_LIMIT (64u * 1024u)
#define DRAIN_SECONDS 2.0
enum { PROCESS_WAKE, PROCESS_OUT, PROCESS_ERR, PROCESS_IN, PROCESS_EVENTS };

typedef struct process_queue {
    unsigned char* bytes;
    size_t capacity, head, count;
} process_queue;

struct xide_process {
    xmutex lock;
    xthread* worker;
    int wakeFd;
    char *program, *directory, *logPath, *errorLogPath;
    char** arguments;
    xprocessenv* environment;
    size_t argumentCount, environmentCount;
    process_queue out, err, in;
    int interactive, separateStderr, cancel, closeInput, inputRetired;
    double began;
    xide_process_info info;
    void (*notify)(void*);
    void* notifyUser;
};

static size_t minimum(size_t left, size_t right)
{
    return left < right ? left : right;
}

/* Writes are at most one queue's capacity. Only output may discard bytes. */
static size_t append(process_queue* queue, const void* data, size_t size)
{
    size_t dropped = queue->count > queue->capacity - size ? queue->count - (queue->capacity - size) : 0;
    queue->head = (queue->head + dropped) % queue->capacity;
    queue->count -= dropped;
    size_t end = (queue->head + queue->count) % queue->capacity;
    size_t first = minimum(size, queue->capacity - end);
    memcpy(queue->bytes + end, data, first);
    memcpy(queue->bytes, (const unsigned char*)data + first, size - first);
    queue->count += size;
    return dropped;
}

static void consume(process_queue* queue, size_t size)
{
    queue->head = (queue->head + size) % queue->capacity;
    queue->count -= size;
}

static void notifyOwner(xide_process* process)
{
    xrtMutexLock(&process->lock);
    void (*notify)(void*) = process->notify;
    void* user = process->notifyUser;
    xrtMutexUnlock(&process->lock);
    if(notify) notify(user);
}

static void wakeWorker(void* user)
{
    xide_process* process = user;
    uint64_t value = 1;
    ssize_t written;
    do written = write(process->wakeFd, &value, sizeof(value)); while(written < 0 && errno == EINTR);
    /* EAGAIN means a wake is already pending. The descriptor lives through
       Future Watch removal and the worker join. */
}

static void failure(xide_process* process, const char* operation, const char* detail, int code)
{
    xrtMutexLock(&process->lock);
    process->info.ioError = 1;
    if(!*process->info.error) {
        if(code) snprintf(process->info.error, sizeof(process->info.error), "%s: %s (system error %d)",
                          operation, detail ? detail : "unknown", code);
        else snprintf(process->info.error, sizeof(process->info.error), "%s%s%s",
                      operation, detail ? ": " : "", detail ? detail : "");
    }
    xrtMutexUnlock(&process->lock);
    notifyOwner(process);
}

static void xrtFailure(xide_process* process, const char* operation)
{
    const xerror* error = xrtGetError();
    /* Locking may change the thread-local XRT error. Copy it first. */
    int code = error ? xrtErrorSystemCode(error) : 0;
    const char* detail = error ? xrtErrorMessage(error) : NULL;
    char message[384];
    if(detail) snprintf(message, sizeof(message), "%s", detail);
    failure(process, operation, detail ? message : NULL, code);
}

static void systemFailure(xide_process* process, const char* operation, int code)
{
    char message[384];
    snprintf(message, sizeof(message), "%s", strerror(code));
    failure(process, operation, message, code);
}

static int openWake(void)
{
    int fd = eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK);
    if(fd >= 0 && fd <= STDERR_FILENO) {
        int distinct = fcntl(fd, F_DUPFD_CLOEXEC, STDERR_FILENO + 1);
        close(fd);
        return distinct;
    }
    return fd;
}

static int watchStream(xprocess* native, xprocessstream stream, struct pollfd* poll)
{
    poll->fd = (int)xrtProcessStreamNative(native, stream);
    if(poll->fd < 0) {
        errno = EBADF;
        return 0;
    }
    int flags = fcntl(poll->fd, F_GETFL);
    return flags >= 0 && fcntl(poll->fd, F_SETFL, flags | O_NONBLOCK) == 0;
}

static void closeStream(xprocess* native, xprocessstream stream, struct pollfd* poll)
{
    if(poll->fd < 0) return;
    xrtProcessClose(native, stream);
    poll->fd = -1;
}

static void closeInput(xide_process* process, xprocess* native, struct pollfd* poll)
{
    if(poll->fd < 0) return;
    closeStream(native, XPROCESS_STDIN, poll);
    xrtMutexLock(&process->lock);
    process->inputRetired = 1;
    xrtMutexUnlock(&process->lock);
    notifyOwner(process);
}

static void readOutput(xide_process* process, xprocess* native, struct pollfd* poll, int stderrChannel, xfile log)
{
    unsigned char bytes[16384];
    ssize_t size = read(poll->fd, bytes, sizeof(bytes));
    if(size <= 0) {
        if(size < 0) {
            int code = errno;
            if(code == EINTR || code == EAGAIN) return;
            systemFailure(process, "Process output failed", code);
        }
        closeStream(native, stderrChannel ? XPROCESS_STDERR : XPROCESS_STDOUT, poll);
        return;
    }
    if(log && !xrtWriteFull(log, bytes, (size_t)size, NULL))
        xrtFailure(process, "Unable to write the raw process log");
    xrtMutexLock(&process->lock);
    if(stderrChannel) process->info.stderrDroppedBytes += append(&process->err, bytes, (size_t)size);
    else process->info.droppedBytes += append(&process->out, bytes, (size_t)size);
    xrtMutexUnlock(&process->lock);
    notifyOwner(process);
}

static void writeInput(xide_process* process, xprocess* native, struct pollfd* poll)
{
    xrtMutexLock(&process->lock);
    process_queue* queue = &process->in;
    size_t size = minimum(queue->count, queue->capacity - queue->head);
    ssize_t written = 0;
    /* The borrowed Linux XRT stdin endpoint is a socketpair. Keep it
       nonblocking and suppress SIGPIPE without a process-wide handler. */
    if(size && !process->cancel) written = send(poll->fd, queue->bytes + queue->head, size, MSG_NOSIGNAL);
    int code = errno;
    if(written > 0) consume(queue, (size_t)written);
    xrtMutexUnlock(&process->lock);
    if(written > 0) notifyOwner(process);
    else if(written < 0 && code != EINTR && code != EAGAIN) {
        systemFailure(process, "Program input failed", code);
        closeInput(process, native, poll);
    }
}

static void supervise(xide_process* process, xprocess* native, struct pollfd* events, xfile out, xfile err)
{
    double deadline = 0;
    int stopped = 0;
    for(;;) {
        int exited = xrtProcessState(native) == XPROCESS_EXITED;
        xrtMutexLock(&process->lock);
        int stop = process->cancel || process->info.ioError;
        int inputReady = process->in.count != 0;
        int inputDone = process->closeInput && !inputReady;
        xrtMutexUnlock(&process->lock);

        if(exited || stop || inputDone) closeInput(process, native, &events[PROCESS_IN]);
        if(exited && events[PROCESS_OUT].fd < 0 && events[PROCESS_ERR].fd < 0) break;
        if(stop && !exited && !stopped) {
            stopped = 1;
            if(!xrtProcessKillTree(native)) xrtFailure(process, "Unable to stop the process tree");
        }
        if((exited || stopped) && !deadline) deadline = xrtTimer() + DRAIN_SECONDS;
        int timeout = -1;
        if(deadline) {
            double left = deadline - xrtTimer();
            if(left <= 0) {
                failure(process, "Process pipes did not close after exit or cancellation", NULL, 0);
                break;
            }
            timeout = (int)(left * 1000) + 1;
        }

        int watchInput = inputReady && events[PROCESS_IN].fd >= 0;
        int count = poll(events, watchInput ? PROCESS_EVENTS : PROCESS_IN, timeout);
        if(count < 0) {
            if(errno == EINTR) continue;
            systemFailure(process, "Unable to wait for the process pipes", errno);
            if(!exited && !stopped) xrtProcessKillTree(native);
            break;
        }
        if(!count) continue;
        if(events[PROCESS_WAKE].revents & POLLIN) {
            uint64_t value;
            ssize_t bytes = read(process->wakeFd, &value, sizeof(value));
            (void)bytes;
        }
        if(events[PROCESS_OUT].revents) readOutput(process, native, &events[PROCESS_OUT], 0, out);
        if(events[PROCESS_ERR].revents) readOutput(process, native, &events[PROCESS_ERR], 1, err);
        if(watchInput && events[PROCESS_IN].revents) writeInput(process, native, &events[PROCESS_IN]);
    }
}

static void finishLog(xide_process* process, xfile log)
{
    if(!log) return;
    if(!xrtFlush(log)) xrtFailure(process, "Unable to flush the raw process log");
    if(!xrtClose(log)) xrtFailure(process, "Unable to close the raw process log");
}

static int32 processWorker(void* user)
{
    xide_process* process = user;
    xfile out = NULL, err = NULL;
    xprocess* native = NULL;
    xprocessstatus status = {0};
    xfuture* future = NULL;
    xfuturewatch watch;
    xfuturewatchresult registered = XFUTURE_WATCH_ERROR;
    struct pollfd events[PROCESS_EVENTS] = {
        [PROCESS_WAKE] = {.fd=process->wakeFd, .events=POLLIN},
        [PROCESS_OUT] = {.fd=-1, .events=POLLIN},
        [PROCESS_ERR] = {.fd=-1, .events=POLLIN},
        [PROCESS_IN] = {.fd=-1, .events=POLLOUT},
    };
    uint32 flags = XFILE_WRITE | XFILE_CREATE | XFILE_TRUNCATE;
    if(process->logPath && !(out = xideIoOpen(process->logPath, flags))) {
        xrtFailure(process, "Unable to create the raw process log");
        goto finish;
    }
    if(process->errorLogPath && !(err = xideIoOpen(process->errorLogPath, flags))) {
        xrtFailure(process, "Unable to create the raw stderr log");
        goto finish;
    }
    xrtMutexLock(&process->lock);
    int cancelled = process->cancel;
    xrtMutexUnlock(&process->lock);
    if(cancelled) goto finish;

    xprocessconfig config;
    xrtProcessConfigInit(&config);
    config.Program = process->program;
    config.Args = (const char* const*)process->arguments;
    config.ArgCount = process->argumentCount;
    config.WorkDir = process->directory;
    config.Env = process->environment;
    config.EnvCount = process->environmentCount;
    config.NewGroup = true;
    config.Stdin.Mode = process->interactive ? XPROCESS_IO_PIPE : XPROCESS_IO_NULL;
    config.Stdout.Mode = XPROCESS_IO_PIPE;
    config.Stderr.Mode = process->separateStderr ? XPROCESS_IO_PIPE : XPROCESS_IO_MERGE;
    native = xrtProcessSpawn(&config);
    if(!native) {
        xrtFailure(process, "Unable to start the program");
        goto finish;
    }
    xrtMutexLock(&process->lock);
    process->info.started = 1;
    process->info.id = xrtProcessId(native);
    process->info.state = XIDE_PROCESS_RUNNING;
    xrtMutexUnlock(&process->lock);
    notifyOwner(process);

    if(!watchStream(native, XPROCESS_STDOUT, &events[PROCESS_OUT]) ||
       (process->separateStderr && !watchStream(native, XPROCESS_STDERR, &events[PROCESS_ERR])) ||
       (process->interactive && !watchStream(native, XPROCESS_STDIN, &events[PROCESS_IN]))) {
        systemFailure(process, "Unable to configure process pipes", errno);
    } else {
        future = xrtProcessWaitAsync(native);
        if(future && xrtFutureWatchInit(&watch, wakeWorker, NULL, process))
            registered = xrtFutureWatchAdd(future, &watch);
        if(registered == XFUTURE_WATCH_ERROR) xrtFailure(process, "Unable to watch the process exit");
    }
    if(registered == XFUTURE_WATCH_ERROR) {
        if(xrtProcessState(native) != XPROCESS_EXITED) {
            xrtProcessKillTree(native);
            xrtProcessWaitFor(native, XIDE_XRT_TIMEOUT_MS(2000));
        }
    } else {
        supervise(process, native, events, out, err);
    }
    if(xrtProcessState(native) == XPROCESS_EXITED) xrtProcessStatus(native, &status);

finish:
    if(registered == XFUTURE_WATCH_PENDING) xrtFutureWatchRemove(future, &watch);
    if(future) xrtFutureDestroy(future);
    if(native) xrtProcessDestroy(native);
    finishLog(process, err);
    finishLog(process, out);
    xrtMutexLock(&process->lock);
    process->info.exit = status;
    process->info.durationMs = (unsigned long long)((xrtTimer() - process->began) * 1000);
    process->info.cancelled = process->cancel;
    process->info.state = XIDE_PROCESS_FINISHED;
    xrtMutexUnlock(&process->lock);
    notifyOwner(process);
    return 0;
}

static char* optionalCopy(const char* value)
{
    return value ? strdup(value) : NULL;
}

static int copySpec(xide_process* process, const xide_process_spec* spec)
{
    process->program = strdup(spec->program);
    process->directory = optionalCopy(spec->directory);
    process->logPath = optionalCopy(spec->logPath);
    if(!process->program || (spec->directory && !process->directory) || (spec->logPath && !process->logPath)) return 0;
    if(spec->separateStderr && process->logPath) {
        static const char suffix[] = ".stderr";
        size_t size = strlen(process->logPath);
        if(size > SIZE_MAX - sizeof(suffix)) return 0;
        process->errorLogPath = malloc(size + sizeof(suffix));
        if(!process->errorLogPath) return 0;
        memcpy(process->errorLogPath, process->logPath, size);
        memcpy(process->errorLogPath + size, suffix, sizeof(suffix));
    }

    process->arguments = calloc(spec->argumentCount + 1, sizeof(*process->arguments));
    process->environment = calloc(spec->environmentCount + 1, sizeof(*process->environment));
    if(!process->arguments || !process->environment) return 0;
    process->argumentCount = spec->argumentCount;
    process->environmentCount = spec->environmentCount;
    for(size_t i = 0; i < spec->argumentCount; ++i) {
        process->arguments[i] = optionalCopy(spec->arguments[i]);
        if(!process->arguments[i]) return 0;
    }
    for(size_t i = 0; i < spec->environmentCount; ++i) {
        process->environment[i].Name = optionalCopy(spec->environment[i].Name);
        process->environment[i].Value = optionalCopy(spec->environment[i].Value);
        if(!process->environment[i].Name || (spec->environment[i].Value && !process->environment[i].Value)) return 0;
    }
    return 1;
}

static int allocQueue(process_queue* queue, size_t capacity)
{
    queue->capacity = capacity;
    queue->bytes = malloc(capacity);
    return queue->bytes != NULL;
}

static xide_process* startProcess(const xide_process_spec* spec, size_t maximum, char* error, size_t capacity)
{
    if(error && capacity) *error = 0;
    if(!spec || !spec->program || !*spec->program || (spec->argumentCount && !spec->arguments) ||
       (spec->environmentCount && !spec->environment) ||
       spec->argumentCount >= SIZE_MAX / sizeof(char*) || spec->environmentCount >= SIZE_MAX / sizeof(xprocessenv) ||
       (spec->stdoutCapacity && (spec->stdoutCapacity < 16384u || spec->stdoutCapacity > maximum))) {
        if(error && capacity) snprintf(error, capacity, "Invalid process request");
        return NULL;
    }
    xide_process* process = calloc(1, sizeof(*process));
    if(!process) goto failed;
    if(!xrtMutexInit(&process->lock)) {
        free(process);
        goto failed;
    }
    process->wakeFd = openWake();
    process->began = xrtTimer();
    process->info.state = XIDE_PROCESS_STARTING;
    process->interactive = spec->interactive;
    process->separateStderr = spec->separateStderr;
    if(process->wakeFd >= 0 && copySpec(process, spec) &&
       allocQueue(&process->out, spec->stdoutCapacity ? spec->stdoutCapacity : OUTPUT_LIMIT) &&
       (!spec->interactive || allocQueue(&process->in, INPUT_LIMIT)) &&
       (!spec->separateStderr || allocQueue(&process->err, OUTPUT_LIMIT))) {
        process->worker = xrtThreadCreate(processWorker, process, 0);
        if(process->worker) return process;
    }
    xideProcessDestroy(process);
failed:
    if(error && capacity) snprintf(error, capacity, "Unable to allocate or start the process worker");
    return NULL;
}

xide_process* xideProcessStart(const xide_process_spec* spec, char* error, size_t capacity)
{
    return startProcess(spec, 16u * 1024u * 1024u, error, capacity);
}

xide_process* xideProcessStartExtended(const xide_process_spec* spec, char* error, size_t capacity)
{
    return startProcess(spec, 80u * 1024u * 1024u, error, capacity);
}

void xideProcessSetWake(xide_process* process, void (*wake)(void*), void* user)
{
    if(!process) return;
    xrtMutexLock(&process->lock);
    process->notify = wake;
    process->notifyUser = user;
    xrtMutexUnlock(&process->lock);
    notifyOwner(process);
}

void xideProcessGetInfo(xide_process* process, xide_process_info* info)
{
    if(!process || !info) return;
    xrtMutexLock(&process->lock);
    *info = process->info;
    if(process->cancel && info->state != XIDE_PROCESS_FINISHED) info->state = XIDE_PROCESS_STOPPING;
    xrtMutexUnlock(&process->lock);
}

static size_t readQueue(xide_process* process, process_queue* queue, void* data, size_t capacity)
{
    if(!data || !capacity || !queue->capacity) return 0;
    xrtMutexLock(&process->lock);
    size_t size = minimum(queue->count, capacity);
    size_t first = minimum(size, queue->capacity - queue->head);
    memcpy(data, queue->bytes + queue->head, first);
    memcpy((unsigned char*)data + first, queue->bytes, size - first);
    consume(queue, size);
    xrtMutexUnlock(&process->lock);
    return size;
}

size_t xideProcessRead(xide_process* process, void* data, size_t capacity)
{
    return process ? readQueue(process, &process->out, data, capacity) : 0;
}

size_t xideProcessReadError(xide_process* process, void* data, size_t capacity)
{
    return process ? readQueue(process, &process->err, data, capacity) : 0;
}

static int inputOpen(const xide_process* process)
{
    return process->interactive && !process->closeInput && !process->cancel && !process->inputRetired &&
           process->info.state != XIDE_PROCESS_FINISHED;
}

int xideProcessInputOpen(xide_process* process)
{
    if(!process) return 0;
    xrtMutexLock(&process->lock);
    int open = inputOpen(process);
    xrtMutexUnlock(&process->lock);
    return open;
}

int xideProcessWrite(xide_process* process, const void* data, size_t size)
{
    if(!process || (!data && size)) return 0;
    xrtMutexLock(&process->lock);
    int okay = inputOpen(process) && size <= INPUT_LIMIT - process->in.count;
    if(okay && size) append(&process->in, data, size);
    xrtMutexUnlock(&process->lock);
    if(okay && size) wakeWorker(process);
    return okay;
}

void xideProcessCloseInput(xide_process* process)
{
    if(!process) return;
    xrtMutexLock(&process->lock);
    process->closeInput = 1;
    xrtMutexUnlock(&process->lock);
    wakeWorker(process);
}

void xideProcessCancel(xide_process* process)
{
    if(!process) return;
    xrtMutexLock(&process->lock);
    if(process->info.state != XIDE_PROCESS_FINISHED) process->cancel = 1;
    xrtMutexUnlock(&process->lock);
    if(process->wakeFd >= 0) wakeWorker(process);
}

void xideProcessDestroy(xide_process* process)
{
    if(!process) return;
    if(process->worker) {
        xideProcessCancel(process);
        xrtThreadWait(process->worker);
        xrtThreadDestroy(process->worker);
    }
    if(process->wakeFd >= 0) close(process->wakeFd);
    for(size_t i = 0; i < process->argumentCount; ++i) free(process->arguments[i]);
    for(size_t i = 0; i < process->environmentCount; ++i) {
        free((void*)process->environment[i].Name);
        free((void*)process->environment[i].Value);
    }
    free(process->arguments);
    free(process->environment);
    free(process->program);
    free(process->directory);
    free(process->logPath);
    free(process->errorLogPath);
    free(process->out.bytes);
    free(process->err.bytes);
    free(process->in.bytes);
    xrtMutexDestroy(&process->lock);
    free(process);
}
