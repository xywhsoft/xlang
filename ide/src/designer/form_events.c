#include "designer/form_events.h"
#include "lang/languages.h"
#include "platform/path.h"
#include "platform/utf8.h"
#include <ctype.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char formExtension[] = ".xform.json";

int xideFormStemValid(const char* stem)
{
    if (!stem || !*stem) return 0;
    size_t length = strlen(stem);
    if (length >= XIDE_FORM_STEM_CAPACITY || !xidePlatformUtf8(stem,length)) return 0;
    /* Keep the filename a single component that is safe in generated imports. */
    for (const unsigned char* p=(const unsigned char*)stem; *p; ++p)
        if (*p<32 || strchr("<>:\"/\\|?*",*p)) return 0;
    return 1;
}

int xideFormStem(const char* path, char stem[XIDE_FORM_STEM_CAPACITY])
{
    if (!path) return 0;
    const char* name = xidePathFilename(path);
    size_t length = strlen(name), suffix = sizeof(formExtension) - 1;
    if (length <= suffix || length - suffix >= XIDE_FORM_STEM_CAPACITY || _stricmp(name + length - suffix, formExtension)) return 0;
    memcpy(stem, name, length - suffix);
    stem[length - suffix] = 0;
    return xideFormStemValid(stem);
}

char* xideFormSibling(const char* path, const char* suffix)
{
    char stem[XIDE_FORM_STEM_CAPACITY], name[XIDE_FORM_STEM_CAPACITY + 32];
    if (!xideFormStem(path, stem)) return NULL;
    int length = snprintf(name, sizeof(name), "%s%s", stem, suffix);
    if (length < 0 || (size_t)length >= sizeof(name)) return NULL;
    char* directory = xidePathDirectory(path);
    char* sibling = directory ? xidePathResolve(directory, name) : NULL;
    free(directory);
    return sibling;
}

static int tokenIs(const char* text, const xui_code_token_t* token, const char* value)
{
    size_t size = strlen(value);
    return (size_t)(token->iEndOffset - token->iStartOffset) == size &&
        memcmp(text + token->iStartOffset, value, size) == 0;
}

static int lexBusiness(xide_document* document, const char** text, xui_code_token_t** tokens, int* count)
{
    *tokens = NULL;
    *count = 0;
    xui_code_language_t language = {.iSize = sizeof(language)};
    xui_code_document core = xuiCodeEditGetDocument(document->editor);
    *text = xuiCodeDocumentGetText(core);
    if (!*text || xuiCodeLanguageRegistryFind(xuiCodeEditGetLanguageRegistry(document->editor), "xlang", &language) != XUI_OK ||
        !language.onLex || language.onLex(core, 0, -1, NULL, 0, count, language.pUser) != XUI_OK ||
        *count < 0 || (size_t)*count > SIZE_MAX / sizeof(**tokens)) return XUI_ERROR_INVALID_STATE;
    if (!*count) return XUI_OK;
    *tokens = malloc((size_t)*count * sizeof(**tokens));
    if (!*tokens) return XUI_ERROR_OUT_OF_MEMORY;
    int result = language.onLex(core, 0, -1, *tokens, *count, count, language.pUser);
    if (result != XUI_OK) {
        free(*tokens);
        *tokens = NULL;
    }
    return result;
}

static int closingToken(const char* text, const xui_code_token_t* tokens, int count, int i,
                        const xide_form_control* control)
{
    const xide_form_event_argument* arguments=control->eventArguments;
    for (const xide_form_event_argument* arg = arguments; arg && arg->type; ++arg) {
        if (i + 2 >= count || !tokenIs(text,&tokens[i++],",")) return -1;
        const char* type = arg->type;
        const char* dot;
        while ((dot = strchr(type,'.'))) {
            size_t length = (size_t)(dot-type);
            if (i + 2 >= count || (size_t)(tokens[i].iEndOffset-tokens[i].iStartOffset) != length ||
                memcmp(text+tokens[i].iStartOffset,type,length) || !tokenIs(text,&tokens[i+1],".")) return -1;
            i += 2;
            type = dot+1;
        }
        if (!tokenIs(text,&tokens[i++],type)) return -1;
        if (i >= count || tokens[i++].iKind != XUI_CODE_TOKEN_IDENTIFIER) return -1;
    }
    if (i+1>=count || !tokenIs(text,&tokens[i],")")) return -1;
    int hasResult=tokenIs(text,&tokens[i+1],"as");
    if (!xideFormEventDefaultReturn(control)) return hasResult ? -1 : i;
    return hasResult && i+2<count && tokenIs(text,&tokens[i+2],"c_int") ? i+2 : -1;
}

int xideFormEventFind(xide_document* document, const char* handler, const xide_form_control* control, int* bodyOffset)
{
    if (!document || !handler || !control || !bodyOffset) return XUI_ERROR_INVALID_ARGUMENT;
    const char* sender=xideFormEventSender(control);
    const char* text;
    int count;
    xui_code_token_t* tokens;
    int result = lexBusiness(document, &text, &tokens, &count);
    if (result == XUI_OK) {
        result = XUI_ERROR_NOT_FOUND;
        for (int i = 1; i < count; ++i) {
            if (!tokenIs(text, &tokens[i - 1], "func") || !tokenIs(text, &tokens[i], handler)) continue;
            if (result == XUI_OK || i < 2 || i + 8 >= count ||
                !tokenIs(text, &tokens[i - 2], "export") || !tokenIs(text, &tokens[i + 1], "(") ||
                !tokenIs(text, &tokens[i + 2], "FormControls") || tokens[i + 3].iKind != XUI_CODE_TOKEN_IDENTIFIER ||
                !tokenIs(text, &tokens[i + 4], ",") || !tokenIs(text, &tokens[i + 5], "xui") ||
                !tokenIs(text, &tokens[i + 6], ".") || !tokenIs(text, &tokens[i + 7], sender) ||
                tokens[i + 8].iKind != XUI_CODE_TOKEN_IDENTIFIER) {
                result = XUI_ERROR_INVALID_STATE;
                break;
            }
            int close = closingToken(text, tokens, count, i + 9, control);
            if (close < 0) { result = XUI_ERROR_INVALID_STATE; break; }
            const char* next = strchr(text + tokens[close].iEndOffset, '\n');
            *bodyOffset = next ? (int)(next - text + 1) : tokens[close].iEndOffset;
            result = XUI_OK;
        }
    }
    free(tokens);
    return result;
}

int xideFormLegacyNotice(const char* stem,char* line,size_t capacity)
{
    int length=snprintf(line,capacity,"// 原 C 业务源码保存在 %s.legacy.c。下方为已绑定的 xlang 事件入口。",stem);
    return length>0 && (size_t)length<capacity ? length : 0;
}

static const char* const formModuleSuffixes[]={".designer.xl", ".events.g.xl"};

static int appendText(xbuffer* output,const char* text)
{
    return xrtBufferAppend(output,(xbytesview){(cbytes)text,strlen(text)});
}

static int isQuotedModule(const char* text,size_t size)
{
    return size>2 && text[0]=='"' && text[size-1]=='"' &&
        !memchr(text+1,'"',size-2) && !memchr(text+1,'\n',size-2) && !memchr(text+1,'\r',size-2);
}

static int formModule(const char* path,const char* directory,const char* stem)
{
    char* parent=xidePathDirectory(path);
    int matching=parent && xidePathLexicalEqual(parent,directory);
    free(parent);
    if (!matching) return -1;
    const char* name=xidePathFilename(path);
    for (int i=0;i<(int)(sizeof(formModuleSuffixes)/sizeof(*formModuleSuffixes));++i) {
        char filename[XIDE_FORM_STEM_CAPACITY+24];
        int size=snprintf(filename,sizeof(filename),"%s%s",stem,formModuleSuffixes[i]);
        if (size<3 || (size_t)size>=sizeof(filename)) continue;
        if (!_stricmp(filename,name)) return i;
        filename[size-3]=0;
        if (!_stricmp(filename,name)) return i;
    }
    return -1;
}

/* Source imports derive their implicit namespace from the path spelling. */
static char* implicitNamespace(const char* path)
{
    path+=strspn(path,"./\\");
    char* name=_strdup(path);
    if (!name) return NULL;
    size_t size=strlen(name);
    if (size>=3 && !_stricmp(name+size-3,".xl")) name[size-3]=0;
    for (char* p=name;*p;++p) if (*p=='/' || *p=='\\') *p='.';
    return name;
}

static int canAlias(const char* name)
{
    const unsigned char* p=(const unsigned char*)name;
    if (!(*p=='_' || *p>=0x80 || isalpha(*p)) || xideXlangReservedWord(name)) return 0;
    for (++p;*p;++p) if (!(*p=='_' || *p>=0x80 || isalnum(*p))) return 0;
    return 1;
}

static int copyError(xide_model_error* error,const char* message,const char* module)
{
    if (error) {
        error->code=XIDE_MODEL_INVALID;
        snprintf(error->message,sizeof(error->message),message,module);
    }
    return 0;
}

static int localModuleExists(const char* absolute,int* package)
{
    *package=0;
    int directory=xidePathIsDirectory(absolute);
    if (directory) {
        char* manifest=xidePathResolve(absolute,"xlang.package.json");
        if (!manifest) return -1;
        *package=xidePathExists(manifest) && !xidePathIsDirectory(manifest);
        free(manifest);
        if (*package) return 1;
    } else if (xidePathHasExtension(absolute,".json") && xidePathExists(absolute)) {
        *package=1;
        return 1;
    }
    if (xidePathHasExtension(absolute,".xl")) return !directory && xidePathExists(absolute);
    size_t size=strlen(absolute);
    char* source=malloc(size+4);
    if (!source) return -1;
    memcpy(source,absolute,size);
    memcpy(source+size,".xl",4);
    int exists=xidePathExists(source) && !xidePathIsDirectory(source);
    free(source);
    return exists;
}

static int copyModule(xbuffer* output,const char* text,const xui_code_token_t* token,size_t* cursor,
                      const char* from,const char* to,const char* beforeStem,const char* afterStem,
                      int moved,int implicit,xide_model_error* error)
{
    size_t start=(size_t)token->iStartOffset, end=(size_t)token->iEndOffset;
    if (token->iKind!=XUI_CODE_TOKEN_STRING || !isQuotedModule(text+start,end-start)) return 1;
    char* name=xrtStrDupN(text+start+1,end-start-2);
    if (!name) return 0;
    char *absolute=NULL,*relative=NULL,*previousName=NULL,*newName=NULL;
    int okay=1;
    if (name[0]=='/' || name[0]=='\\' || name[1]==':') goto done;
    int explicitPath=strpbrk(name,"/\\")!=NULL;
    int sourceFile=xidePathHasExtension(name,".xl");
    if (!explicitPath && !sourceFile) goto done;
    absolute=xidePathResolveLexical(from,name);
    if (!absolute) { okay=0; goto done; }
    int generated=formModule(absolute,from,beforeStem);
    int package=0;
    char companion[XIDE_FORM_STEM_CAPACITY+28];
    if (generated>=0) {
        snprintf(companion,sizeof(companion),"./%s%s",afterStem,formModuleSuffixes[generated]);
    } else {
        if (!moved) goto done;
        /* The compiler can also resolve imports relative to its working
           directory. Keep that spelling when the source directory has no match. */
        int exists=localModuleExists(absolute,&package);
        if (exists<=0) { okay=exists==0; goto done; }
        relative=xidePathRelative(to,absolute);
        if (!relative) { okay=0; goto done; }
    }
    const char* target=generated>=0 ? companion : relative;
    if (!strcmp(target,name)) goto done;
    int alias=0;
    /* Path imports that resolve to a package use the manifest's namespace. */
    if (implicit && !package) {
        previousName=implicitNamespace(name);
        newName=implicitNamespace(target);
        if (!previousName || !newName) { okay=0; goto done; }
        alias=strcmp(previousName,newName)!=0;
        if (alias && !canAlias(previousName)) {
            okay=copyError(error,"请为导入 %s 指定显式别名，再将窗体另存到此目录。",name);
            goto done;
        }
    }
    okay=xrtBufferAppend(output,(xbytesview){(cbytes)(text+*cursor),start-*cursor}) && appendText(output,"\"") &&
        ((target[0]=='.' || xrtPathIsAbs(target)) || appendText(output,"./")) && appendText(output,target) && appendText(output,"\"");
    if (okay && alias) okay=appendText(output," as ") && appendText(output,previousName);
    if (okay) *cursor=end;
done:
    xrtFree(name); free(absolute); free(relative); free(previousName); free(newName);
    return okay;
}

char* xideFormCopyBusiness(xide_document* document, const char* destination,
                           const char* beforeStem, const char* afterStem, int hasArchive, xide_model_error* error)
{
    if (error) *error=(xide_model_error){0};
    const char* text;
    int count=0;
    xui_code_token_t* tokens=NULL;
    char* from=xidePathDirectory(document->path),*to=xidePathDirectory(destination);
    int okay=from && to && lexBusiness(document,&text,&tokens,&count)==XUI_OK;
    int moved=okay && !xidePathLexicalEqual(from,to);
    char oldNotice[XIDE_FORM_STEM_CAPACITY+256],newNotice[XIDE_FORM_STEM_CAPACITY+256];
    if (okay && hasArchive)
        okay=xideFormLegacyNotice(beforeStem,oldNotice,sizeof(oldNotice)) &&
            xideFormLegacyNotice(afterStem,newNotice,sizeof(newNotice));
    xbuffer output;
    int initialized=okay && xrtBufferInit(&output);
    okay=initialized;
    size_t cursor = 0;
    for (int i = 0; okay && i < count; ++i) {
        if (hasArchive && tokens[i].iKind==XUI_CODE_TOKEN_COMMENT && tokenIs(text,&tokens[i],oldNotice)) {
            size_t start=(size_t)tokens[i].iStartOffset;
            okay=xrtBufferAppend(&output,(xbytesview){(cbytes)(text+cursor),start-cursor}) && appendText(&output,newNotice);
            cursor=(size_t)tokens[i].iEndOffset;
            continue;
        }
        if (tokens[i].iKind!=XUI_CODE_TOKEN_STRING) continue;
        int previous=i-1, next=i+1;
        while (previous>=0 && tokens[previous].iKind==XUI_CODE_TOKEN_COMMENT) --previous;
        while (next<count && tokens[next].iKind==XUI_CODE_TOKEN_COMMENT) ++next;
        if (previous<0 || tokens[previous].iKind!=XUI_CODE_TOKEN_KEYWORD) continue;
        int before=previous-1;
        while (before>=0 && tokens[before].iKind==XUI_CODE_TOKEN_COMMENT) --before;
        if (before>=0 && !tokenIs(text,&tokens[before],";") &&
            !memchr(text+tokens[before].iEndOffset,'\n',(size_t)(tokens[previous].iStartOffset-tokens[before].iEndOffset))) continue;
        int direct=tokenIs(text,&tokens[previous],"import");
        int selective=tokenIs(text,&tokens[previous],"from") && next<count && tokenIs(text,&tokens[next],"import");
        if (!direct && !selective) continue;
        int implicit=direct && (next==count || !tokenIs(text,&tokens[next],"as"));
        okay=copyModule(&output,text,&tokens[i],&cursor,from,to,beforeStem,afterStem,moved,implicit,error);
    }
    char* copied = NULL;
    if (okay && xrtBufferAppend(&output, (xbytesview){(cbytes)(text + cursor), strlen(text + cursor) + 1})) {
        xbytesview value = xrtBufferView(&output);
        copied = malloc(value.Size);
        if (copied) memcpy(copied, value.Data, value.Size);
    }
    if (initialized) xrtBufferUnit(&output);
    if (!copied && (!error || !error->code)) copyError(error,"无法复制原窗体的业务源码。","");
    free(tokens); free(from); free(to);
    return copied;
}

int xideFormFormatEventStub(const char* stem, const char* handler, const xide_form_control* control,
                           char* stub, size_t capacity, int* bodyOffset)
{
    if (!stub || !capacity || !control || (stem && !xideFormStemValid(stem)) || !uidIdentifierValid(handler))
        return XUI_ERROR_INVALID_ARGUMENT;
    const char* sender=xideFormEventSender(control);
    const xide_form_event_argument* arguments=control->eventArguments;
    const char* body=xideFormEventDefaultReturn(control);
    const char* result=body ? " as c_int" : "";
    if (!body) body="";
    char parameters[256] = {0};
    size_t used = 0;
    for (const xide_form_event_argument* arg = arguments; arg && arg->type; ++arg) {
        int length = snprintf(parameters+used,sizeof(parameters)-used,", %s %s",arg->type,arg->name);
        if (length < 0 || (size_t)length >= sizeof(parameters)-used) return XUI_ERROR_BUFFER_TOO_SMALL;
        used += (size_t)length;
    }
    int length;
    if (stem)
        length = snprintf(stub, capacity, "import xui\nfrom \"./%s.designer.xl\" import FormControls\n\n"
                          "export func %s(FormControls form, xui.%s sender%s)%s\n\n%send\n", stem,handler,sender,parameters,result,body);
    else
        length = snprintf(stub, capacity, "\n\nexport func %s(FormControls form, xui.%s sender%s)%s\n\n%send\n", handler,sender,parameters,result,body);
    if (length < 6 || (size_t)length >= capacity) return XUI_ERROR_BUFFER_TOO_SMALL;
    if (bodyOffset) *bodyOffset=length-(int)strlen(body)-5;
    return XUI_OK;
}

int xideFormEventAppend(xide_document* document, const char* stem, const char* handler,
                        const xide_form_control* control, int* bodyOffset)
{
    if (!document || !xideFormStemValid(stem) || !bodyOffset) return XUI_ERROR_INVALID_ARGUMENT;
    xui_code_document core=xuiCodeEditGetDocument(document->editor);
    int end=xuiCodeDocumentGetLength(core), offset;
    char stub[XIDE_FORM_STEM_CAPACITY+512];
    int status=xideFormFormatEventStub(end ? NULL : stem,handler,control,stub,sizeof(stub),&offset);
    if (status!=XUI_OK) return status;
    if (end<0 || end>INT_MAX-(int)strlen(stub)) return XUI_ERROR_BUFFER_TOO_SMALL;
    status=xuiCodeDocumentReplace(core,end,end,stub);
    if (status==XUI_OK) *bodyOffset=end+offset;
    return status;
}
