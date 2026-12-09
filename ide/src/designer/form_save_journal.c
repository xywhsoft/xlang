#include "designer/form_save_journal.h"
#include "designer/form_events.h"
#include "platform/file_io.h"
#include "platform/path.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef __linux__
#include <sys/file.h>
#endif

#define JOURNAL_LIMIT (48u * 1024u * 1024u)

static const char* const suffixes[] = {".designer.xl", ".events.g.xl"};
static const char journalFormat[] = "xlang-form-save-1";

static int failure(xide_model_error* error, int code, const char* message)
{
    if (error) {
        error->code = code;
        snprintf(error->message, sizeof(error->message), "%s", message);
    }
    return 0;
}

static xstrview view(const char* text) { return (xstrview){text, strlen(text)}; }
static xvalue* field(const xvalue* object, const char* key) { return xrtValueObjectGet(object, view(key)); }

static int probe(const char* path, xfileinfo* info)
{
    /* Missing journal/outputs are ordinary states and must not poison XUI's
       typed cell callbacks through the shared XRT error slot. */
    xerror* previous = xrtTakeError();
    int found = xideIoStat(path, 0, info);
    xrtSetErrorTake(previous);
    return found;
}

static int hash(const void* data, size_t size, unsigned char out[32])
{
    xsha256 state;
    xrtSha256Init(&state);
    return (!size || xrtSha256Update(&state, data, size)) && xrtSha256Final(&state, out);
}

static int setHash(xvalue* object, const char* name, const char* text)
{
    unsigned char digest[32];
    if (!text || !hash(text, strlen(text), digest)) return 0;
    char* encoded = xrtBase64EncodeNew(digest, sizeof(digest), NULL);
    int okay = encoded && xrtValueObjectSetNew(object, view(name), xrtValueString(view(encoded)));
    xrtFree(encoded);
    return okay;
}

static int readHash(const xvalue* object, const char* key, unsigned char out[32])
{
    xstrview value;
    size_t size = 0;
    return xrtValueGetString(field(object, key), &value) && value.Size == 44 &&
        xrtBase64Decode(value.Data, value.Size, out, 32, &size, NULL) && size == 32;
}

static char* cacheFile(const char* form, const char* suffix)
{
    char stem[XIDE_FORM_STEM_CAPACITY];
    if (!xideFormStem(form, stem)) return NULL;
    char* base = xidePathDirectory(form);
    char* cache = base ? xidePathResolve(base, ".xlang-ide/forms") : NULL;
    char name[XIDE_FORM_STEM_CAPACITY + 12];
    snprintf(name, sizeof(name), "%s%s", stem, suffix);
    char* path = cache ? xidePathResolve(cache, name) : NULL;
    free(cache);
    free(base);
    return path;
}

static int removeFile(const char* path)
{
    char* native = xidePathNativeUtf8(path);
    int removed = native && xrtFileDelete(native);
    free(native);
    return removed;
}

static int openGuard(xide_form_save_guard* guard, const char* form, xide_model_error* error)
{
    *guard = (xide_form_save_guard){0};
    guard->path = cacheFile(form, ".pending");
    char* lockPath = cacheFile(form, ".lock");
    char* directory = lockPath ? xidePathDirectory(lockPath) : NULL;
    char* native = lockPath ? xidePathNativeUtf8(lockPath) : NULL;
    if (guard->path && native && directory && xideIoCreateDirectories(directory)) {
        xfileoptions options = {.Flags = XFILE_READ | XFILE_WRITE | XFILE_CREATE | XFILE_NOFOLLOW,
            .Mode = 0600, .Share = 0};
        guard->lock = xrtFileOpen(native, &options);
#ifdef __linux__
        if (guard->lock && flock((int)xrtFileNative(guard->lock), LOCK_EX | LOCK_NB)) {
            (void)xrtClose(guard->lock);
            guard->lock = NULL;
        }
#endif
    }
    free(native);
    free(directory);
    free(lockPath);
    if (!guard->lock) {
        xideFormSaveGuardClose(guard);
        return failure(error, XIDE_MODEL_CONFLICT, "无法取得窗体保存锁。请检查目录权限或其他正在保存此窗体的 IDE。");
    }
    return 1;
}

int xideFormSaveGuardOpen(xide_form_save_guard* guard, const char* form, xide_model_error* error)
{
    xerror* previous = xrtTakeError();
    int result = openGuard(guard, form, error);
    xrtSetErrorTake(previous);
    return result;
}

void xideFormSaveGuardClose(xide_form_save_guard* guard)
{
    if (guard->lock) (void)xrtClose(guard->lock);
    free(guard->path);
    *guard = (xide_form_save_guard){0};
}

int xideFormSaveJournalPending(const char* form)
{
    char* path = cacheFile(form, ".pending");
    xfileinfo info;
    int pending = path && probe(path, &info);
    free(path);
    return pending;
}

int xideFormSaveJournalClear(const xide_form_save_guard* guard)
{
    xfileinfo info;
    return !probe(guard->path, &info) ||
        (info.Type == XFILE_TYPE_FILE && removeFile(guard->path));
}

int xideFormSaveJournalPrepare(const xide_form_save_guard* guard, const char* before, const char* after,
                             const xide_form_output outputs[2], xide_model_error* error)
{
    if (!outputs[0].changed && !outputs[1].changed) return 1;
    xfileinfo info;
    if (probe(guard->path, &info))
        return failure(error, XIDE_MODEL_CONFLICT, "上次窗体保存事务尚未收尾。");
    xvalue* record = xrtValueObject();
    xvalue* entries = xrtValueArray();
    int okay = record && entries && xrtValueObjectSetNew(record, view("format"), xrtValueString(view(journalFormat))) &&
        setHash(record, "before", before) && setHash(record, "after", after);
    for (int i = 0; okay && i < 2; ++i) {
        const xide_form_output* output = &outputs[i];
        if (!output->changed) { okay = xrtValueArrayAppendNew(entries, xrtValueNull()); continue; }
        xvalue* entry = xrtValueObject();
        char* old = output->existed ? xrtBase64EncodeNew(output->original.raw, output->original.rawLength, NULL) : NULL;
        okay = entry && (!output->existed || old) && setHash(entry, "after", output->source) &&
            xrtValueObjectSetNew(entry, view("old"), old ? xrtValueString(view(old)) : xrtValueNull()) &&
            xrtValueArrayAppend(entries, entry);
        xrtFree(old);
        xrtValueRelease(entry);
    }
    if (okay) okay = xrtValueObjectSet(record, view("files"), entries);
    size_t length = 0;
    char* json = okay ? xrtJsonStringify(record, false, &length) : NULL;
    okay = json && length <= JOURNAL_LIMIT && xideIoWriteAtomic(guard->path, (xbytesview){(cbytes)json, length});
    xrtFree(json);
    xrtValueRelease(entries);
    xrtValueRelease(record);
    return okay || failure(error, XIDE_MODEL_IO, "无法记录窗体保存事务，窗体尚未写入。");
}

typedef struct recovery_file {
    char* path;
    xide_file_snapshot current;
    unsigned char* original;
    size_t size;
    int restore;
} recovery_file;

static int prepareRecovery(recovery_file* file, const xvalue* entry, const char* form, int index,
                           xide_document_store* store, int committed)
{
    if (!entry) return 0;
    if (xrtValueType(entry) == XVALUE_NULL) return 1;
    unsigned char after[32], before[32];
    if (!readHash(entry, "after", after)) return 0;
    xvalue* previous = field(entry, "old");
    if (!previous) return 0;
    int existed = xrtValueType(previous) != XVALUE_NULL;
    if (existed) {
        xstrview data;
        if (!xrtValueGetString(previous, &data)) return 0;
        file->original = xrtBase64DecodeNew(data.Data, data.Size, &file->size, NULL);
        if (!file->original || !hash(file->original, file->size, before)) return 0;
    }
    file->path = xideFormSibling(form, suffixes[index]);
    if (!file->path) return 0;
    xide_document* open = xideDocumentsFind(store, file->path);
    if (open && open->open && open->dirty) return 0;
    xfileinfo info;
    if (!probe(file->path, &info)) return !committed && !existed;
    if (!xideFileSnapshotInspect(file->path, &file->current, NULL)) return 0;
    int isAfter = !memcmp(file->current.sha256, after, sizeof(after));
    if (committed) return isAfter;
    if (existed && !memcmp(file->current.sha256, before, sizeof(before))) return 1;
    file->restore = isAfter;
    return isAfter;
}

int xideFormSaveJournalRecover(const xide_form_save_guard* guard, const char* form,
                             xide_document_store* store, xide_model_error* error)
{
    xfileinfo info;
    if (!probe(guard->path, &info)) return 1;
    xide_file_snapshot journal, formBaseline;
    if (!xideFileSnapshotInspect(guard->path, &journal, error)) return 0;
    size_t size = 0;
    unsigned char* bytes = xideIoReadAllLimit(guard->path, JOURNAL_LIMIT, &size);
    xvalue* record = bytes ? xrtJsonParse((xstrview){(char*)bytes, size}) : NULL;
    xrtFree(bytes);
    xide_text_file saved = {0};
    unsigned char before[32], after[32], actual[32];
    xstrview format;
    int okay = record && xrtValueGetString(field(record, "format"), &format) &&
        format.Size == sizeof(journalFormat) - 1 && !memcmp(format.Data, journalFormat, format.Size) &&
        readHash(record, "before", before) && readHash(record, "after", after) &&
        xideFileSnapshotInspect(form, &formBaseline, error) && xideTextFileRead(form, &saved, error) &&
        hash(saved.text, strlen(saved.text), actual);
    /* If the form's bytes are the same in both versions, the old document is
       still a valid rollback root. This includes interrupted recreation of a missing generated file. */
    int committed = okay && memcmp(actual, before, sizeof(before)) && !memcmp(actual, after, sizeof(after));
    if (okay) okay = committed || !memcmp(actual, before, sizeof(before));
    xvalue* files = field(record, "files");
    if (okay) okay = files && xrtValueType(files) == XVALUE_ARRAY && xrtValueCount(files) == 2;
    recovery_file recovery[2] = {{0}};
    for (int i = 0; okay && i < 2; ++i)
        okay = prepareRecovery(&recovery[i], xrtValueArrayAt(files, i), form, i, store, committed);
    xide_file_snapshot current;
    if (okay) okay = xideFileSnapshotInspect(guard->path, &current, NULL) && xideFileSnapshotEqual(&journal, &current);
    if (okay) okay = xideFileSnapshotInspect(form, &current, NULL) && xideFileSnapshotEqual(&formBaseline, &current);
    for (int i = 1; okay && i >= 0; --i) {
        recovery_file* file = &recovery[i];
        if (!file->restore) continue;
        okay = xideFileSnapshotInspect(file->path, &current, NULL) && xideFileSnapshotEqual(&file->current, &current);
        if (okay) okay = file->original ? xideIoWriteAtomic(file->path, (xbytesview){file->original, file->size}) : removeFile(file->path);
    }
    for (int i = 0; i < 2; ++i) {
        free(recovery[i].path);
        xrtFree(recovery[i].original);
    }
    xideTextFileClear(&saved);
    xrtValueRelease(record);
    if (okay) okay = xideFormSaveJournalClear(guard);
    return okay || failure(error, XIDE_MODEL_CONFLICT, "上次窗体保存中断，现有文件与事务记录不符。文件已保留，请检查生成源码和保存记录。");
}
