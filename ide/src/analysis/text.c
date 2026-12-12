#include "analysis/text.h"
#include <xrt.h>
#include <limits.h>
#include <stdint.h>
#include <string.h>

#ifdef XLS_COMPILER_XRT
#define XLS_DIGEST_CHUNK (64u*1024u)
#define XLS_DIGEST_LIMIT (8u*1024u*1024u)
typedef struct xls_text_digest {
    unsigned char sha256[32];
    xsha256 prefixes[];
} xls_text_digest;
#endif

struct xls_text {
    xatomic32 references;
    xstrbuf bytes;
    xarray lines;
#ifdef XLS_COMPILER_XRT
    xatomicptr overlayDigest,normalizedDigest;
#endif
};

#ifdef XLS_COMPILER_XRT
static size_t digestCapacity(size_t size)
{
    return size>=XLS_DIGEST_CHUNK && size<=XLS_DIGEST_LIMIT ?
        sizeof(xls_text_digest)+(size/XLS_DIGEST_CHUNK+1)*sizeof(xsha256) : 0;
}
static const char* overlayBytes(const xls_text* text,size_t* size)
{
    const char* bytes=xlsTextData(text);*size=xlsTextSize(text);
    if(*size>=3 && !memcmp(bytes,"\xef\xbb\xbf",3)) {bytes+=3;*size-=3;}
    return bytes;
}
int xlsTextOverlayDigest(xls_text* text,const xls_text* previous,unsigned char digest[32])
{
    if(!text || !digest)return 0;
    size_t size=0;const char* bytes=overlayBytes(text,&size);
    const xls_text_digest* cached=xrtAtomicPtrLoad(&text->overlayDigest,XMEMORY_ACQUIRE);
    if(cached) {memcpy(digest,cached->sha256,32);return 1;}
    size_t capacity=digestCapacity(xlsTextSize(text));
    xls_text_digest* next=capacity ? xrtMalloc(capacity) : NULL;
    if(!next)return xrtSha256(bytes,size,digest);

    size_t reused=0;
    const xls_text_digest* prior=previous ? xrtAtomicPtrLoad(&previous->overlayDigest,XMEMORY_ACQUIRE) : NULL;
    if(prior) {
        size_t oldSize=0;const char* old=overlayBytes(previous,&oldSize);
        size_t overlap=oldSize<size ? oldSize : size;
        while(overlap-reused>=XLS_DIGEST_CHUNK && !memcmp(old+reused,bytes+reused,XLS_DIGEST_CHUNK))
            reused+=XLS_DIGEST_CHUNK;
        memcpy(next->prefixes,prior->prefixes,(1+reused/XLS_DIGEST_CHUNK)*sizeof(xsha256));
    } else xrtSha256Init(next->prefixes);

    size_t offset=reused;
    xsha256 state=next->prefixes[offset/XLS_DIGEST_CHUNK];
    while(size-offset>=XLS_DIGEST_CHUNK) {
        if(!xrtSha256Update(&state,bytes+offset,XLS_DIGEST_CHUNK))goto fallback;
        offset+=XLS_DIGEST_CHUNK;
        next->prefixes[offset/XLS_DIGEST_CHUNK]=state;
    }
    if(!xrtSha256Update(&state,bytes+offset,size-offset) || !xrtSha256Final(&state,next->sha256))goto fallback;
    memcpy(digest,next->sha256,32);
    ptr expected=NULL;
    if(!xrtAtomicPtrCompareExchange(&text->overlayDigest,&expected,next,XMEMORY_RELEASE,XMEMORY_RELAXED))
        xrtFree(next);
    return 1;
fallback:
    xrtFree(next);
    return xrtSha256(bytes,size,digest);
}
int xlsTextNormalizedDigest(xls_text* text,xls_normalized_digest* out,int (*cancelled)(void*),void* user)
{
    if(!text || !out || (cancelled && cancelled(user)))return 0;
    const xls_normalized_digest* cached=xrtAtomicPtrLoad(&text->normalizedDigest,XMEMORY_ACQUIRE);
    if(cached){*out=*cached;return 1;}

    const char* bytes=xlsTextData(text);
    size_t size=xlsTextSize(text),length=0,at=0;
    xsha256 state;xrtSha256Init(&state);
    while(at<size){
        if(cancelled && cancelled(user))return 0;
        size_t available=size-at;
        size_t limit=available>XLS_DIGEST_CHUNK ? XLS_DIGEST_CHUNK : available;
        const char* cr=memchr(bytes+at,'\r',limit);
        size_t run=cr ? (size_t)(cr-(bytes+at)) : limit;
        if(run && !xrtSha256Update(&state,bytes+at,run))return 0;
        at+=run;length+=run;
        if(cr){
            if(!xrtSha256Update(&state,"\n",1))return 0;
            ++at;++length;
            if(at<size && bytes[at]=='\n')++at;
        }
    }
    xls_normalized_digest result={.size=length};
    if((cancelled && cancelled(user)) || !xrtSha256Final(&state,result.sha256))return 0;
    *out=result;
    xls_normalized_digest* next=xrtMalloc(sizeof(*next));
    if(next){
        *next=result;
        ptr expected=NULL;
        if(!xrtAtomicPtrCompareExchange(&text->normalizedDigest,&expected,next,XMEMORY_RELEASE,XMEMORY_RELAXED))
            xrtFree(next);
    }
    return 1;
}
#endif

static void setError(enum xls_text_error* error, enum xls_text_error value)
{ if(error) *error=value; }

const char* xlsTextError(enum xls_text_error error)
{
    static const char* messages[]={"OK", "Invalid text request", "Invalid UTF-8 source",
        "Invalid UTF-16 edit range", "Text capacity exceeded", "Cannot allocate text snapshot"};
    return error>=XLS_TEXT_OK && error<=XLS_TEXT_MEMORY ? messages[error] : messages[XLS_TEXT_ARGUMENT];
}

const char* xlsTextData(const xls_text* text)
{ return text && text->bytes.Data ? text->bytes.Data : ""; }
size_t xlsTextSize(const xls_text* text) { return text ? text->bytes.Size : 0; }
size_t xlsTextLines(const xls_text* text) { return text ? text->lines.Count : 0; }
size_t xlsTextStorageBytes(const xls_text* text)
{
    if(!text || text->bytes.Capacity==SIZE_MAX || text->lines.Capacity>SIZE_MAX/sizeof(size_t)) return 0;
    size_t bytes=sizeof(*text),data=text->bytes.Data ? text->bytes.Capacity+1 : 0;
    size_t lines=text->lines.Capacity*sizeof(size_t);
    if(data>SIZE_MAX-bytes || lines>SIZE_MAX-bytes-data) return 0;
    bytes+=data+lines;
#ifdef XLS_COMPILER_XRT
    size_t digest=digestCapacity(text->bytes.Size)+sizeof(xls_normalized_digest);
    if(digest>SIZE_MAX-bytes)return 0;
    bytes+=digest;
#endif
    return bytes;
}

static xls_text* allocateText(void)
{
    xls_text* text=xrtMalloc(sizeof(*text));
    if(!text) return NULL;
    memset(text,0,sizeof(*text));
    xrtAtomic32Init(&text->references,1);
#ifdef XLS_COMPILER_XRT
    xrtAtomicPtrInit(&text->overlayDigest,NULL);
    xrtAtomicPtrInit(&text->normalizedDigest,NULL);
#endif
    xrtStrBufInit(&text->bytes);
    if(!xrtArrayInit(&text->lines,sizeof(size_t))) { xrtFree(text); return NULL; }
    return text;
}

xls_text* xlsTextRetain(xls_text* text)
{
    if(text) xrtAtomic32FetchAdd(&text->references,1,XMEMORY_RELAXED);
    return text;
}

void xlsTextRelease(xls_text* text)
{
    if(text && xrtAtomic32FetchSub(&text->references,1,XMEMORY_ACQ_REL)==1) {
#ifdef XLS_COMPILER_XRT
        xrtFree(xrtAtomicPtrLoad(&text->overlayDigest,XMEMORY_ACQUIRE));
        xrtFree(xrtAtomicPtrLoad(&text->normalizedDigest,XMEMORY_ACQUIRE));
#endif
        xrtArrayUnit(&text->lines);
        xrtStrBufFree(&text->bytes);
        xrtFree(text);
    }
}

static int valid(const char* text, size_t length)
{ return (!length || text) && (!length || !memchr(text,0,length)) && xrtUtf8Valid((xstrview){text ? text : "",length},NULL); }

static int appendLineStarts(xls_text* text, size_t at, size_t end)
{
    const char* bytes=xlsTextData(text);
    while(at<end) {
        char c=bytes[at++];
        if(c!='\r' && c!='\n') continue;
        if(c=='\r' && at<end && bytes[at]=='\n') ++at;
        if(!xrtArrayPush(&text->lines,&at)) return 0;
    }
    return 1;
}

static int indexLines(xls_text* text)
{
    size_t start=0;
    return xrtArrayPush(&text->lines,&start) && appendLineStarts(text,0,text->bytes.Size);
}

xls_text* xlsTextCreate(const char* text, size_t length, size_t limit, enum xls_text_error* error)
{
    setError(error,XLS_TEXT_OK);
    if(length>limit || length==(size_t)-1) { setError(error,XLS_TEXT_LIMIT); return NULL; }
    if(!valid(text,length)) { setError(error,XLS_TEXT_ENCODING); return NULL; }
    xls_text* result=allocateText();
    if(!result || !xrtStrBufAppend(&result->bytes,(xstrview){text ? text : "",length}) || !indexLines(result)) {
        xlsTextRelease(result); setError(error,XLS_TEXT_MEMORY); return NULL;
    }
    return result;
}

static int containsZeroByte(uint64_t value)
{
    return ((value-UINT64_C(0x0101010101010101)) & ~value & UINT64_C(0x8080808080808080))!=0;
}

/* Scan complete words within the requested span, then handle the tail
 * bytewise. memcpy permits unaligned starts without reading past the span. */
static size_t asciiLinePrefix(const char* bytes, size_t length)
{
    size_t at=0;
    while(length-at>=sizeof(uint64_t)) {
        uint64_t word;
        memcpy(&word,bytes+at,sizeof(word));
        if((word & UINT64_C(0x8080808080808080)) ||
           containsZeroByte(word ^ UINT64_C(0x0d0d0d0d0d0d0d0d)) ||
           containsZeroByte(word ^ UINT64_C(0x0a0a0a0a0a0a0a0a))) break;
        at+=sizeof(word);
    }
    while(at<length && (unsigned char)bytes[at]<0x80 && bytes[at]!='\r' && bytes[at]!='\n') ++at;
    return at;
}

static int columnOffset(const char* bytes, size_t size, size_t start, size_t column, size_t* offset)
{
    size_t at=start, units=0;
    while(at<size && units<column) {
        if((unsigned char)bytes[at]<0x80) {
            size_t remaining=column-units;
            size_t ascii=asciiLinePrefix(bytes+at,remaining<size-at ? remaining : size-at);
            if(!ascii) break;
            at+=ascii; units+=ascii; continue;
        }
        uint32 scalar=0; size_t read=0;
        if(xrtUtf8Decode((xstrview){bytes+at,size-at},&scalar,&read)!=XUTF_OK) return 0;
        size_t width=scalar>0xffff ? 2u : 1u;
        if(width>column-units) return 0;
        units+=width; at+=read;
    }
    *offset=at; return 1;
}

int xlsTextOffset(const xls_text* text, xls_position position, size_t* offset)
{
    if(!text || !offset || position.line>=text->lines.Count) return 0;
    const size_t* start=xrtArrayConstGet(&text->lines,position.line);
    return columnOffset(xlsTextData(text),text->bytes.Size,*start,position.character,offset);
}

static inline size_t lineStartAfter(const size_t* lines, size_t count, size_t offset)
{
    size_t first=0;
    while(first<count) {
        size_t middle=first+(count-first)/2;
        if(lines[middle]<=offset) first=middle+1; else count=middle;
    }
    return first;
}

static inline int positionAt(const xls_text* text, size_t offset, size_t bom, int utf16, xls_position* position)
{
    if(!text || !position || offset<bom || offset>text->bytes.Size) return 0;
    const size_t* lines=(const size_t*)text->lines.Data;
    size_t line=lineStartAfter(lines,text->lines.Count,offset)-1,at=line ? lines[line] : bom,units=0;
    const char* bytes=xlsTextData(text);
    while(at<offset) {
        if((unsigned char)bytes[at]<0x80) {
            size_t ascii=asciiLinePrefix(bytes+at,offset-at);
            if(!ascii) return 0;
            at+=ascii; units+=ascii; continue;
        }
        uint32 scalar; size_t read;
        if(xrtUtf8Decode((xstrview){bytes+at,offset-at},&scalar,&read)!=XUTF_OK) return 0;
        units+=utf16 && scalar>0xffff ? 2u : 1u; at+=read;
    }
    *position=(xls_position){line,units}; return 1;
}

int xlsTextPosition(const xls_text* text, size_t offset, xls_position* position)
{ return positionAt(text,offset,0,1,position); }

int xlsTextCompilerPosition(const xls_text* text, size_t offset, int* line, int* column)
{
    size_t bom=xlsTextSize(text)>=3 && !memcmp(xlsTextData(text),"\xef\xbb\xbf",3) ? 3 : 0;
    xls_position position;
    if(!line || !column || !positionAt(text,offset,bom,0,&position) || position.line>=INT_MAX || position.character>=INT_MAX) return 0;
    *line=(int)position.line+1; *column=(int)position.character+1; return 1;
}

#include "analysis/text_span.h"

static int spanEdit(const xls_text* base, const char* right, xls_text_span span, xls_text_edit* edit)
{
    if(!xlsTextPosition(base,span.start,&edit->start) || !xlsTextPosition(base,span.beforeEnd,&edit->end)) return 0;
    edit->hasRange=1;
    edit->text=right+span.start;
    edit->length=span.afterEnd-span.start;
    return 1;
}

int xlsTextDiff(const xls_text* base, const xls_text* updated, xls_text_edit* edit)
{
    if(!base || !updated || !edit) return -1;
    memset(edit,0,sizeof(*edit));
    const char *left=xlsTextData(base),*right=xlsTextData(updated);
    xls_text_span span;int changed=xlsTextSpanDiff(left,xlsTextSize(base),right,xlsTextSize(updated),NULL,NULL,&span);
    if(changed<=0)return changed;
    return spanEdit(base,right,span,edit) ? 1 : -1;
}

static int bufferOffset(const xstrbuf* buffer, const xarray* prefix, xls_position position, size_t* offset)
{
    size_t line=position.line<prefix->Count ? position.line : prefix->Count-1;
    size_t at=*(const size_t*)xrtArrayConstGet(prefix,line);
    const char* bytes=buffer->Data ? buffer->Data : "";
    while(at<buffer->Size && line<position.line) {
        char c=bytes[at++];
        if(c=='\r' || c=='\n') {
            if(c=='\r' && at<buffer->Size && bytes[at]=='\n') ++at;
            ++line;
        }
    }
    return line==position.line && columnOffset(bytes,buffer->Size,at,position.character,offset);
}

static size_t utf16Length(const char* bytes, size_t length)
{
    size_t at=0,units=0;
    while(at<length) {
        uint32 scalar=0; size_t read=0;
        if(xrtUtf8Decode((xstrview){bytes+at,length-at},&scalar,&read)!=XUTF_OK) return (size_t)-1;
        units+=scalar>0xffff ? 2u : 1u; at+=read;
    }
    return units;
}

static int editBounds(const xls_text* text, const xls_text_edit* edit, const xarray* prefix, size_t limit,
                      size_t* start, size_t* end, enum xls_text_error* error)
{
    if(edit->length>limit) { setError(error,XLS_TEXT_LIMIT); return 0; }
    if(!valid(edit->text,edit->length)) { setError(error,XLS_TEXT_ENCODING); return 0; }
    *start=0; *end=text->bytes.Size;
    if(edit->hasRange) {
        if(edit->start.line>edit->end.line || (edit->start.line==edit->end.line &&
            edit->start.character>edit->end.character)) goto range;
        int okay=prefix ? bufferOffset(&text->bytes,prefix,edit->start,start) &&
            bufferOffset(&text->bytes,prefix,edit->end,end) :
            xlsTextOffset(text,edit->start,start) && xlsTextOffset(text,edit->end,end);
        if(!okay || *end<*start || (edit->hasRangeLength &&
            utf16Length(xlsTextData(text)+*start,*end-*start)!=edit->rangeLength)) goto range;
    } else if(edit->hasRangeLength) { setError(error,XLS_TEXT_ARGUMENT); return 0; }
    if(edit->length>limit-(text->bytes.Size-(*end-*start))) { setError(error,XLS_TEXT_LIMIT); return 0; }
    return 1;
range:
    setError(error,XLS_TEXT_RANGE);
    return 0;
}

static int indexSingleEdit(xls_text* result, const xls_text* base, size_t start, size_t end, size_t inserted)
{
    const char* before=xlsTextData(base);
    size_t size=base->bytes.Size;
    /* Include a byte on each unchanged side and move either cut past a
     * complete CRLF. This also captures CRLF pairs formed by the edit. */
    size_t left=start ? start-1 : 0;
    if(left && before[left]=='\n' && before[left-1]=='\r') --left;
    size_t right=end+(end<size);
    if(right<size && before[right]=='\n' && before[right-1]=='\r') ++right;
    size_t newRight=start+inserted+(right-end);

    const size_t* previous=(const size_t*)base->lines.Data;
    size_t prefix=lineStartAfter(previous,base->lines.Count,left);
    size_t suffix=lineStartAfter(previous,base->lines.Count,right);
    if(!xrtArrayAppend(&result->lines,previous,prefix) || !appendLineStarts(result,left,newRight)) return 0;
    if(suffix<base->lines.Count) {
        size_t added=result->lines.Count;
        if(!xrtArrayAppend(&result->lines,previous+suffix,base->lines.Count-suffix)) return 0;
        size_t* lines=(size_t*)result->lines.Data;
        if(newRight!=right)for(size_t i=added;i<result->lines.Count;++i) lines[i]=newRight+(lines[i]-right);
    }
    return 1;
}

static xls_text* spliceText(const xls_text* base, size_t start, size_t end, xstrview insert)
{
    const char* before=xlsTextData(base);
    size_t suffix=base->bytes.Size-end;
    xls_text* result=allocateText();
    if(result && xrtStrBufReserve(&result->bytes,start+insert.Size+suffix) &&
       xrtStrBufAppend(&result->bytes,(xstrview){before,start}) &&
       xrtStrBufAppend(&result->bytes,insert) &&
       xrtStrBufAppend(&result->bytes,(xstrview){before+end,suffix}) &&
       indexSingleEdit(result,base,start,end,insert.Size)) return result;
    xlsTextRelease(result);
    return NULL;
}

static xls_text* applySingle(const xls_text* base, const xls_text_edit* edit, size_t limit, enum xls_text_error* error)
{
    if(!edit->hasRange && !edit->hasRangeLength) return xlsTextCreate(edit->text,edit->length,limit,error);
    size_t start,end;
    if(!editBounds(base,edit,NULL,limit,&start,&end,error)) return NULL;
    xls_text* result=spliceText(base,start,end,(xstrview){edit->text ? edit->text : "",edit->length});
    if(!result) setError(error,XLS_TEXT_MEMORY);
    return result;
}

xls_text* xlsTextUpdateFromBytes(xls_text* base, const char* text, size_t length,
                                size_t limit, xls_text_edit* edit)
{
    if(edit) *edit=(xls_text_edit){0};
    if(!base || !edit || (!text && length) || length>limit || xlsTextSize(base)>limit || limit==SIZE_MAX) return NULL;
    const char* right=text ? text : "";
    xls_text_span span;
    int changed=xlsTextSpanDiff(xlsTextData(base),xlsTextSize(base),right,length,NULL,NULL,&span);
    if(!changed) return xlsTextRetain(base);

    /* Matching bytes agree with the validated base at scalar boundaries.
     * Validate the changed span before splicing its bytes and line starts. */
    xls_text_edit change={0};
    if(changed<0 || !spanEdit(base,right,span,&change) || !valid(change.text,change.length)) return NULL;
    xls_text* updated=spliceText(base,span.start,span.beforeEnd,(xstrview){change.text,change.length});
    if(!updated) return NULL;
    change.text=xlsTextData(updated)+span.start;
    *edit=change;
    return updated;
}

xls_text* xlsTextApply(const xls_text* base, const xls_text_edit* edits, size_t count,
                     size_t limit, enum xls_text_error* error)
{
    setError(error,XLS_TEXT_OK);
    if(!base || (count && !edits)) { setError(error,XLS_TEXT_ARGUMENT); return NULL; }
    if(count>1024 || base->bytes.Size>limit || limit==(size_t)-1) { setError(error,XLS_TEXT_LIMIT); return NULL; }
    if(!count) return xlsTextRetain((xls_text*)base);
    if(count==1) return applySingle(base,edits,limit,error);
    xls_text* result=allocateText();
    if(!result || !xrtStrBufAppend(&result->bytes,xrtStrBufView(&base->bytes))) goto memory;
    xarray prefix=base->lines;
    const size_t* starts=(const size_t*)prefix.Data;
    for(size_t i=0;i<count;++i) {
        const xls_text_edit* edit=&edits[i];
        size_t start,end;
        if(!editBounds(i ? result : base,edit,i ? &prefix : NULL,limit,&start,&end,error)) goto failed;
        /* A CR immediately before the edit can join an inserted LF. The line
         * at the edit boundary must be scanned again even if it existed before. */
        if(prefix.Count>1 && start<=starts[prefix.Count-1])
            prefix.Count=lineStartAfter(starts,prefix.Count,start ? start-1 : 0);
        size_t retained=result->bytes.Size-(end-start);
        size_t next=retained+edit->length;
        size_t previous=result->bytes.Size;
        if(!xrtStrBufReserve(&result->bytes,next+1)) goto memory;
        if(next>previous && !xrtStrBufResize(&result->bytes,next)) goto memory;
        memmove(result->bytes.Data+start+edit->length,result->bytes.Data+end,previous-end+1);
        if(edit->length) memcpy(result->bytes.Data+start,edit->text,edit->length);
        if(next<=previous && !xrtStrBufResize(&result->bytes,next)) goto memory;
    }
    if(!xrtArrayAppend(&result->lines,starts,prefix.Count) ||
       !appendLineStarts(result,starts[prefix.Count-1],result->bytes.Size)) goto memory;
    return result;
memory:
    setError(error,XLS_TEXT_MEMORY);
failed:
    xlsTextRelease(result); return NULL;
}
