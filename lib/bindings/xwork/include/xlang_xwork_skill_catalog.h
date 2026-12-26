#ifndef XLANG_XWORK_SKILL_CATALOG_H
#define XLANG_XWORK_SKILL_CATALOG_H

#include "xlang_xwork_skills.h"
#include "xlang_xllm_data.h"

typedef struct XL6WorkSkillAccess XL6WorkSkillAccess;
typedef struct XL6WorkSkillCatalog XL6WorkSkillCatalog;
typedef struct XL6WorkSkillRequest {
    const xwork_skill_selection* item;
    xwork_skill_requirement requirement;
    const char* name;
    size_t limit;
    void** data;
    size_t* bytes;
    bool supplied, invalid;
} XL6WorkSkillRequest;

typedef struct XL6WorkSkillCallbacks {
    bool (*allow)(XL6WorkSkillRequest*, void*);
    bool (*read)(XL6WorkSkillRequest*, void*);
    void* user;
} XL6WorkSkillCallbacks;

typedef struct XL6WorkSkillPage {
    XL6WorkSkillCatalog* owner;
    size_t count, cursor, index, capacity;
    bool busy;
    xwork_skill_selection items[];
} XL6WorkSkillPage;

extern const XL6_ForeignViewDescriptorV1 xl6WorkSkillCatalogPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6WorkSkillPagePolicy;
extern const XL6_ForeignViewDescriptorV1 xl6WorkSkillAccessPolicy;

int xl6WorkOpenSkillCatalog(const xwork_skill_source*, size_t, xwork_error*, XL6WorkSkillCatalog**);
void xl6WorkDropSkillCatalog(XL6WorkSkillCatalog*);
int xl6WorkOpenSkillAccess(const XL6WorkSkillCallbacks*, const XL6SessionCallbackOwner*, XL6WorkSkillAccess**);
void xl6WorkDropSkillAccess(XL6WorkSkillAccess*);
int xl6WorkSkillSearch(XL6WorkSkillCatalog*, XL6WorkSkillAccess*, const char*, size_t, size_t,
                       bool, XL6WorkSkillPage**);
bool xl6WorkSkillSearchInto(XL6WorkSkillCatalog*, XL6WorkSkillAccess*, XL6WorkSkillPage*,
                            const char*, size_t, bool);
void xl6WorkDropSkillPage(XL6WorkSkillPage*);
bool xl6WorkSkillInvoke(XL6WorkSkillCatalog*, XL6WorkSkillAccess*, const char*, const char*,
                        const char*, XL6WorkSkillOutput*, xwork_error*, bool);
bool xl6WorkSkillRead(XL6WorkSkillCatalog*, XL6WorkSkillAccess*, const char*, const char*,
                      const char*, size_t, XL6WorkSkillOutput*, xwork_error*, bool);
bool xl6WorkSkillSupply(XL6WorkSkillRequest*, const uint8_t*, size_t);

static inline bool xl6WorkSkillSelect(XL6WorkSkillPage* page, size_t index)
{
    if (index >= page->count) return false;
    page->index = index;
    return true;
}

static inline const xwork_skill_selection* xl6WorkSkillPageItem(const XL6WorkSkillPage* page)
{
    return page->index < page->count ? &page->items[page->index] : NULL;
}

static inline const xwork_skill_selection* xl6WorkSkillRequestItem(const XL6WorkSkillRequest* request)
{
    return request->item;
}

#define XL6_WORK_SKILL_ACCESSOR(Owner, Name, Type, Field, Fallback) \
    static inline Type xl6WorkSkill##Owner##Name(const XL6WorkSkill##Owner* row) \
    { \
        const xwork_skill_selection* item = xl6WorkSkill##Owner##Item(row); \
        return item ? item->Field : Fallback; \
    }
#define XL6_WORK_SKILL_PAIR(Name, Type, Field, Fallback) \
    XL6_WORK_SKILL_ACCESSOR(Page, Name, Type, Field, Fallback) \
    XL6_WORK_SKILL_ACCESSOR(Request, Name, Type, Field, Fallback)
XL6_WORK_SKILL_PAIR(Id, const char*, Id, NULL)
XL6_WORK_SKILL_PAIR(Origin, const char*, Origin, NULL)
XL6_WORK_SKILL_PAIR(Directory, const char*, Directory, NULL)
XL6_WORK_SKILL_PAIR(Name, const char*, Info.Name, NULL)
XL6_WORK_SKILL_PAIR(Description, const char*, Info.Description, NULL)
XL6_WORK_SKILL_PAIR(Digest, const char*, Info.Digest, NULL)
XL6_WORK_SKILL_PAIR(Version, const char*, Info.Version, NULL)
XL6_WORK_SKILL_PAIR(License, const char*, Info.License, NULL)
XL6_WORK_SKILL_PAIR(Compatibility, const char*, Info.Compatibility, NULL)
XL6_WORK_SKILL_PAIR(ArgumentHint, const char*, Info.ArgumentHint, NULL)
XL6_WORK_SKILL_PAIR(AutoInvoke, bool, Info.AutoInvoke, false)
XL6_WORK_SKILL_PAIR(UserInvocable, bool, Info.UserInvocable, false)
XL6_WORK_SKILL_PAIR(AutoResources, bool, Info.AutoResources, false)
XL6_WORK_SKILL_PAIR(BodyBytes, size_t, Info.BodyBytes, 0)

#define XL6_WORK_SKILL_ITEM(Owner, Name, Field) \
    static inline const char* xl6WorkSkill##Owner##Name##At(const XL6WorkSkill##Owner* row, size_t index) \
    { \
        const xwork_skill_selection* item = xl6WorkSkill##Owner##Item(row); \
        return item && index < item->Info.Field.Count ? item->Info.Field.Items[index] : NULL; \
    }
#define XL6_WORK_SKILL_ENTRIES(Name, Field) \
    XL6_WORK_SKILL_PAIR(Name##Count, size_t, Info.Field.Count, 0) \
    XL6_WORK_SKILL_ITEM(Page, Name, Field) \
    XL6_WORK_SKILL_ITEM(Request, Name, Field)
XL6_WORK_SKILL_ENTRIES(Tool, Tools)
XL6_WORK_SKILL_ENTRIES(Mcp, Mcp)
XL6_WORK_SKILL_ENTRIES(Permission, Permissions)
XL6_WORK_SKILL_ENTRIES(Argument, Arguments)
XL6_WORK_SKILL_ENTRIES(Script, Scripts)
XL6_WORK_SKILL_ENTRIES(Template, Templates)
XL6_WORK_SKILL_ENTRIES(Asset, Assets)
#undef XL6_WORK_SKILL_ENTRIES
#undef XL6_WORK_SKILL_ITEM
#undef XL6_WORK_SKILL_PAIR
#undef XL6_WORK_SKILL_ACCESSOR

#endif
