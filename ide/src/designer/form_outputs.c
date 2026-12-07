#include "designer/form_outputs.h"
#include "designer/form_events.h"
#include "platform/file_io.h"
#include "platform/path.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failure(xide_model_error* error, int code, const char* message, const char* path)
{
    if (error) {
        error->code = code;
        snprintf(error->message, sizeof(error->message), "%.120s %.360s", message, path ? path : "");
    }
    return 0;
}

static int unchanged(const char* path, const xide_file_snapshot* expected)
{
    xide_file_snapshot current;
    return xideFileSnapshotInspect(path, &current, NULL) && xideFileSnapshotEqual(expected, &current);
}

static int removeFile(const char* path)
{
    char* native = xidePathNativeUtf8(path);
    int result = native && xrtFileDelete(native);
    free(native);
    return result;
}

static int writeNew(const char* path, xbytesview bytes)
{
    char* directory = xidePathDirectory(path);
    char* token = xideCreateId(".form-save");
    char* temporary = directory && token ? xidePathResolve(directory, token) : NULL;
    int result = temporary && xideIoWriteAtomic(temporary, bytes);
    if (result && !xideIoMove(temporary, path, 0)) {
        (void)removeFile(temporary);
        result = 0;
    }
    free(temporary);
    free(token);
    free(directory);
    return result;
}

int xideFormOutputPrepare(xide_form_output* output, xide_document_store* store, const char* form,
                          const char* suffix, const char* previous, const char* next, xide_model_error* error)
{
    if (!output || !store || !form || !suffix || !next) return 0;
    output->path = xideFormSibling(form, suffix);
    output->source = next;
    if (!output->path) return failure(error, XIDE_MODEL_INVALID, "无法确定生成文件路径。", form);
    xide_document* open = xideDocumentsFind(store, output->path);
    if (open && open->open && open->dirty)
        return failure(error, XIDE_MODEL_CONFLICT, "生成文件有未保存修改。", output->path);
    output->existed = xideIoExists(output->path);
    output->changed = 1;
    if (!output->existed) return 1;
    if (!xideFileSnapshotInspect(output->path, &output->baseline, error) ||
        !xideTextFileRead(output->path, &output->original, error) ||
        !unchanged(output->path, &output->baseline))
        return failure(error, XIDE_MODEL_CONFLICT, "读取期间生成文件发生变化。", output->path);
    output->changed = strcmp(output->original.text, next) != 0;
    if (output->changed && (!previous || strcmp(output->original.text, previous)))
        return failure(error, XIDE_MODEL_CONFLICT, "生成文件含外部修改，请检查并保留这些修改后重试。", output->path);
    return 1;
}

int xideFormOutputWrite(xide_form_output* output, xide_model_error* error)
{
    if (!output || !output->path || !output->source) return 0;
    if (output->existed && !unchanged(output->path, &output->baseline))
        return failure(error, XIDE_MODEL_CONFLICT, "生成文件已在磁盘上修改。", output->path);
    if (!output->changed) return 1;
    xbytesview bytes = {(cbytes)output->source, strlen(output->source)};
    int okay = output->existed ? xideIoWriteAtomic(output->path, bytes) : writeNew(output->path, bytes);
    if (!okay) return failure(error, XIDE_MODEL_CONFLICT, "无法安全写入生成文件。", output->path);
    output->applied = 1;
    xide_file_snapshot written;
    xide_text_file verify = {0};
    okay = xideFileSnapshotInspect(output->path, &written, NULL) &&
        xideTextFileRead(output->path, &verify, NULL) && verify.rawLength == bytes.Size &&
        memcmp(verify.raw, bytes.Data, bytes.Size) == 0 && unchanged(output->path, &written);
    xideTextFileClear(&verify);
    if (!okay)
        return failure(error, XIDE_MODEL_CONFLICT, "无法核对刚写入的生成文件。", output->path);
    output->written = written;
    return 1;
}

int xideFormOutputRestore(xide_form_output* output)
{
    if (!output->applied) return 1;
    if (!unchanged(output->path, &output->written)) return 0;
    if (output->existed)
        return xideIoWriteAtomic(output->path, (xbytesview){output->original.raw, output->original.rawLength});
    return removeFile(output->path);
}

void xideFormOutputClear(xide_form_output* output)
{
    if (!output) return;
    free(output->path);
    xideTextFileClear(&output->original);
    *output = (xide_form_output){0};
}

int xideFormReadLegacyBusiness(const char* form, xide_text_file* archive, xide_model_error* error)
{
    char* path=xideFormSibling(form,".legacy.c");
    if (!path) return failure(error,XIDE_MODEL_MEMORY,"无法准备原 C 业务源码的路径。",form);
    int okay=1;
    if (xidePathExists(path)) {
        xide_file_snapshot baseline;
        unsigned char digest[32];
        okay=xideFileSnapshotInspect(path,&baseline,error) && xideTextFileRead(path,archive,error) &&
            archive->rawLength==baseline.length && xrtSha256(archive->raw,archive->rawLength,digest) &&
            !memcmp(digest,baseline.sha256,sizeof(digest)) && unchanged(path,&baseline);
        if (!okay) {
            xideTextFileClear(archive);
            failure(error,XIDE_MODEL_CONFLICT,"无法稳定读取原 C 业务源码。",path);
        }
    }
    free(path);
    return okay;
}

int xideFormPublishNew(xide_document_store* store, const char* form, const char* json,
                       const xide_form_sources* sources, const char* business, const char* legacyBusiness,
                       xide_model_error* error)
{
    if (xideDocumentsSourcesHeld(store))
        return failure(error, XIDE_MODEL_CONFLICT, "源码事务正在处理文件，暂时无法创建窗体。", form);
    xerror* previous = xrtTakeError();
    xide_form_output outputs[5] = {
        {.path = xideFormSibling(form, ".designer.xl"), .source = sources->designer, .changed = 1},
        {.path = xideFormSibling(form, ".events.g.xl"), .source = sources->events, .changed = 1},
        {.path = xideFormSibling(form, ".xl"), .source = business, .changed = 1},
    };
    size_t count=3;
    if (legacyBusiness)
        outputs[count++]=(xide_form_output){.path=xideFormSibling(form,".legacy.c"),.source=legacyBusiness,.changed=1};
    outputs[count++]=(xide_form_output){.path=xidePathResolve(NULL,form),.source=json,.changed=1};
    int okay = 1;
    for (size_t i = 0; okay && i < count; ++i) {
        xide_document* document = outputs[i].path ? xideDocumentsFind(store, outputs[i].path) : NULL;
        if (!outputs[i].path || xidePathExists(outputs[i].path) || (document && document->open))
            okay = failure(error, XIDE_MODEL_CONFLICT, "目标窗体或配套文件已存在，请选择新名称。", outputs[i].path);
    }
    for (size_t i = 0; okay && i < count; ++i)
        okay = xideFormOutputWrite(&outputs[i], error);
    if (!okay)
        for (size_t i = count; i > 0; --i)
            if (!xideFormOutputRestore(&outputs[i - 1]))
                failure(error, XIDE_MODEL_CONFLICT, "创建期间有目标文件发生变化。请检查新生成的文件。", outputs[i - 1].path);
    for (size_t i = 0; i < count; ++i) xideFormOutputClear(&outputs[i]);
    xrtSetErrorTake(previous);
    return okay;
}
