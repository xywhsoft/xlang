#include "platform/text_file.h"
#include "platform/path.h"
#include "platform/utf8.h"
#include "designer/uid/uidesign.h"
#include <limits.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
static int failure(xide_model_error* error,int code,const char* message)
{
    if(error) { error->code=code; snprintf(error->message,sizeof(error->message),"%s",message); }
    return 0;
}
void xideTextFileClear(xide_text_file* file)
{
    if(!file) return;
    free(file->raw); free(file->text); memset(file,0,sizeof(*file));
}
size_t xideTextFileLimit(const char* path)
{
    static const char suffix[]=".xform.json";
    const char* name=path ? xidePathFilename(path) : "";
    size_t size=strlen(name), extension=sizeof(suffix)-1;
    return size>extension && xrtStrCaseEqual(xrtStrView(name+size-extension),xrtStrView(suffix))
        ? UID_MAX_DOCUMENT_BYTES : XIDE_TEXT_FILE_LIMIT;
}
int xideTextFileRead(const char* path,xide_text_file* file,xide_model_error* error)
{
    return xideTextFileReadLimit(path,xideTextFileLimit(path),file,error);
}
int xideTextFileReadLimit(const char* path,size_t limit,xide_text_file* file,xide_model_error* error)
{
    /* File errors are reported through the IDE model. Keep them out of the
       caller's XRT error slot, including when session restore handles them. */
    xerror* previous=xrtTakeError();
    char* native=path ? xidePathNativeUtf8(path) : NULL; size_t size=0;
    unsigned char* data=native ? xrtFileReadAllLimit(native,limit,&size) : NULL; free(native);
    int okay=data ? xideTextFileDecodeLimit(data,size,limit,file,error) : failure(error,XIDE_MODEL_IO,"Unable to read text file within its size limit.");
    xrtFree(data); xrtSetErrorTake(previous); return okay;
}
int xideTextFileDecode(const unsigned char* data,size_t size,xide_text_file* file,xide_model_error* error)
{
    return xideTextFileDecodeLimit(data,size,XIDE_TEXT_FILE_LIMIT,file,error);
}
int xideTextFileDecodeLimit(const unsigned char* data,size_t size,size_t limit,xide_text_file* file,xide_model_error* error)
{
    xide_text_file loaded={0};
    if(!data || !file || size>limit) return failure(error,XIDE_MODEL_INVALID,"Invalid text data or text exceeds its size limit.");
    size_t start=size>=3 && !memcmp(data,"\xef\xbb\xbf",3) ? 3 : 0;
    if(memchr(data+start,0,size-start) || (size>start && !xidePlatformUtf8((const char*)data+start,size-start))) {
        return failure(error,XIDE_MODEL_INVALID,"Only UTF-8 text files are supported; binary, UTF-16 and invalid UTF-8 files are rejected.");
    }
    loaded.raw=malloc(size+1); loaded.text=malloc(size-start+1);
    if(!loaded.raw || !loaded.text) { xideTextFileClear(&loaded); return failure(error,XIDE_MODEL_MEMORY,"Text file allocation failed."); }
    memcpy(loaded.raw,data,size); loaded.raw[size]=0; loaded.rawLength=size; loaded.bom=start!=0;
    size_t output=0; int crlf=0,lf=0,cr=0;
    for(size_t i=start;i<size;++i) {
        if(data[i]=='\r') { if(i+1<size && data[i+1]=='\n') { ++i; ++crlf; } else ++cr; loaded.text[output++]='\n'; }
        else { if(data[i]=='\n') ++lf; loaded.text[output++]=(char)data[i]; }
    }
    loaded.text[output]=0;
    loaded.eol=crlf>lf && crlf>=cr ? XIDE_TEXT_EOL_CRLF : cr>lf ? XIDE_TEXT_EOL_CR : XIDE_TEXT_EOL_LF;
    xideTextFileClear(file); *file=loaded; return 1;
}
int xideTextFileEncode(const char* text,int length,int bom,int eol,xide_text_file* file,xide_model_error* error)
{
    if(!text || length<0 || !file) return failure(error,XIDE_MODEL_INVALID,"Invalid text serialization request.");
    size_t size=(size_t)length+(bom ? 3u : 0u);
    if(eol==XIDE_TEXT_EOL_CRLF) for(int i=0;i<length;++i) if(text[i]=='\n') ++size;
    xide_text_file encoded={0}; encoded.raw=malloc(size+1); encoded.text=malloc((size_t)length+1);
    if(!encoded.raw || !encoded.text) { xideTextFileClear(&encoded); return failure(error,XIDE_MODEL_MEMORY,"Text serialization allocation failed."); }
    size_t output=0;
    if(bom) { memcpy(encoded.raw,"\xef\xbb\xbf",3); output=3; }
    for(int i=0;i<length;++i) {
        if(text[i]=='\n' && eol==XIDE_TEXT_EOL_CRLF) encoded.raw[output++]='\r';
        encoded.raw[output++]=(unsigned char)(text[i]=='\n' && eol==XIDE_TEXT_EOL_CR ? '\r' : text[i]);
    }
    encoded.raw[output]=0; memcpy(encoded.text,text,(size_t)length); encoded.text[length]=0;
    encoded.rawLength=output; encoded.bom=bom; encoded.eol=eol;
    xideTextFileClear(file); *file=encoded; return 1;
}
