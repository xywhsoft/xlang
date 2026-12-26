#ifndef XLANG_XWORK_SKILLS_H
#define XLANG_XWORK_SKILLS_H

#include "xlang_xwork.h"
#include <__xl_runtime/xl6_foreign_view.h>
#include <string.h>

extern const XL6_ForeignViewDescriptorV1 xl6WorkSkillPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6WorkSkillOutputPolicy;

/* Adopt the native allocation. Expose only copies, including a zero-length
 * bytes view for successful empty resources. A failed operation clears it. */
typedef struct XL6WorkSkillOutput {
    void* data;
    size_t size;
    bool isText;
} XL6WorkSkillOutput;

static inline void xl6WorkInitSkillOutput(XL6WorkSkillOutput* out)
{
    *out = (XL6WorkSkillOutput){0};
}

static inline void xl6WorkDropSkillOutput(XL6WorkSkillOutput* out)
{
    xrtFree(out->data);
    xl6WorkInitSkillOutput(out);
}

static inline bool xl6WorkSkillSetText(XL6WorkSkillOutput* out, char* text)
{
    xl6WorkDropSkillOutput(out);
    if (!text) return false;
    out->data = text;
    out->size = strlen(text);
    out->isText = true;
    return true;
}

static inline const char* xl6WorkSkillText(const XL6WorkSkillOutput* out)
{
    return out->isText ? (const char*)out->data : NULL;
}

static inline void xl6WorkSkillBytes(const XL6WorkSkillOutput* out, xbytesview* bytes)
{
    *bytes = (xbytesview){out->size ? (const uint8_t*)out->data : (const uint8_t*)"", out->size};
}

static inline int xl6WorkSkillParse(xstrview text, xwork_error* issue, xwork_skill_document** result)
{
    *result = xworkSkillParse(text.Data, text.Size, issue);
    return 0;
}

static inline size_t xl6WorkSkillHeaderBytes(xstrview text, bool endOfFile)
{
    return xworkSkillHeaderBytes(text.Data, text.Size, endOfFile);
}

static inline bool xl6WorkSkillExpand(const char* const* names, size_t count, const char* text,
                                      const char* directory, const char* arguments,
                                      XL6WorkSkillOutput* out, xwork_error* issue)
{
    return xl6WorkSkillSetText(out, xworkSkillExpand(text, directory, arguments, names, count, issue));
}

/* Expand host-supplied text using the document's ordered parameter names.
 * This performs no authorization and never exposes a document body. */
static inline bool xl6WorkSkillExpandTemplate(const xwork_skill_document* doc, const char* text,
                                              const char* directory, const char* arguments,
                                              XL6WorkSkillOutput* out, xwork_error* issue)
{
    xwork_skill_info info;
    if (!xworkSkillInfo(doc, &info)) {
        xl6WorkDropSkillOutput(out);
        return false;
    }
    return xl6WorkSkillExpand(info.Arguments.Items, info.Arguments.Count, text, directory, arguments, out, issue);
}

/* The immutable document owns every pointer. Resolve the view during the
 * call so no secondary owner or per-property string table is needed. */
#define XL6_WORK_SKILL_FIELD(Name, Type, Fallback) \
    static inline Type xl6WorkSkill##Name(const xwork_skill_document* doc) \
    { \
        xwork_skill_info info; \
        return xworkSkillInfo(doc, &info) ? info.Name : Fallback; \
    }
XL6_WORK_SKILL_FIELD(Name, const char*, NULL)
XL6_WORK_SKILL_FIELD(Description, const char*, NULL)
XL6_WORK_SKILL_FIELD(Digest, const char*, NULL)
XL6_WORK_SKILL_FIELD(Version, const char*, NULL)
XL6_WORK_SKILL_FIELD(License, const char*, NULL)
XL6_WORK_SKILL_FIELD(Compatibility, const char*, NULL)
XL6_WORK_SKILL_FIELD(ArgumentHint, const char*, NULL)
XL6_WORK_SKILL_FIELD(AutoInvoke, bool, false)
XL6_WORK_SKILL_FIELD(UserInvocable, bool, false)
XL6_WORK_SKILL_FIELD(AutoResources, bool, false)
XL6_WORK_SKILL_FIELD(BodyBytes, size_t, 0)
#undef XL6_WORK_SKILL_FIELD

#define XL6_WORK_SKILL_LIST(Name, Field) \
    static inline size_t xl6WorkSkill##Name##Count(const xwork_skill_document* doc) \
    { \
        xwork_skill_info info; \
        return xworkSkillInfo(doc, &info) ? info.Field.Count : 0; \
    } \
    static inline const char* xl6WorkSkill##Name##At(const xwork_skill_document* doc, size_t index) \
    { \
        xwork_skill_info info; \
        return xworkSkillInfo(doc, &info) && index < info.Field.Count ? info.Field.Items[index] : NULL; \
    }
XL6_WORK_SKILL_LIST(Tool, Tools)
XL6_WORK_SKILL_LIST(Mcp, Mcp)
XL6_WORK_SKILL_LIST(Permission, Permissions)
XL6_WORK_SKILL_LIST(Argument, Arguments)
XL6_WORK_SKILL_LIST(Script, Scripts)
XL6_WORK_SKILL_LIST(Template, Templates)
XL6_WORK_SKILL_LIST(Asset, Assets)
#undef XL6_WORK_SKILL_LIST

#endif
