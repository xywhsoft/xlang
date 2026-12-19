#ifndef XLANG_XWORK_ARTIFACTS_H
#define XLANG_XWORK_ARTIFACTS_H

#include "xlang_xwork.h"
#include <__xl_runtime/xl6_foreign_view.h>

extern const XL6_ForeignViewDescriptorV1 xl6WorkArtifactInfoPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6WorkArtifactChunkPolicy;

typedef struct XL6WorkArtifactInfo {
    xwork_artifact_info value;
    xwork_runtime* owner;
} XL6WorkArtifactInfo;

static inline void xl6WorkArtifactInfoInit(XL6WorkArtifactInfo* row)
{
    xworkArtifactInfoInit(&row->value);
    row->owner = NULL;
}

static inline void xl6WorkDropArtifactInfo(XL6WorkArtifactInfo* row)
{
    xworkRuntimeRelease(row->owner);
}

/* Metadata strings belong to immutable entries. Keep their runtime alive.
 * Resolve into a temporary so a failed lookup leaves the last row valid. */
static inline bool xl6WorkFindArtifact(xwork_runtime* runtime, uint64_t id, size_t index, bool byId,
                                        XL6WorkArtifactInfo* row)
{
    xwork_artifact_info next;
    xworkArtifactInfoInit(&next);
    if (byId ? !xworkRuntimeArtifactGetInfo(runtime, id, &next)
             : !xworkRuntimeArtifactAt(runtime, index, &next))
        return false;
    if (runtime != row->owner) {
        xwork_runtime* held = xworkRuntimeRef(runtime);
        if (!held) return false;
        xl6WorkDropArtifactInfo(row);
        row->owner = held;
    }
    row->value = next;
    return true;
}

static inline bool xl6WorkArtifactGetInfo(xwork_runtime* runtime, uint64_t id, XL6WorkArtifactInfo* row)
{
    return xl6WorkFindArtifact(runtime, id, 0, true, row);
}

static inline bool xl6WorkArtifactAt(xwork_runtime* runtime, size_t index, XL6WorkArtifactInfo* row)
{
    return xl6WorkFindArtifact(runtime, 0, index, false, row);
}

#define XL6_WORK_ARTIFACT(Name, Type, Field) \
    static inline Type xl6WorkArtifact##Name(const XL6WorkArtifactInfo* row) { return row->value.Field; }
XL6_WORK_ARTIFACT(Id, uint64_t, uArtifactId)
XL6_WORK_ARTIFACT(Kind, xwork_artifact_kind, eKind)
XL6_WORK_ARTIFACT(CreatedAtUs, int64_t, iCreatedAtUs)
XL6_WORK_ARTIFACT(AgentId, uint64_t, uAgentId)
XL6_WORK_ARTIFACT(RunId, uint64_t, uRunId)
XL6_WORK_ARTIFACT(TaskId, uint64_t, uTaskId)
XL6_WORK_ARTIFACT(Source, const char*, sSource)
XL6_WORK_ARTIFACT(Path, const char*, sPath)
XL6_WORK_ARTIFACT(MediaType, const char*, sMediaType)
XL6_WORK_ARTIFACT(SizeBytes, uint64_t, uSizeBytes)
XL6_WORK_ARTIFACT(Sha256, const char*, sSha256)
#undef XL6_WORK_ARTIFACT

static inline void xl6WorkChunkBytes(const xwork_artifact_chunk* chunk, xbytesview* bytes)
{
    *bytes = (xbytesview){chunk->iSize ? chunk->pData : (const uint8_t*)"", chunk->iSize};
}

#endif
