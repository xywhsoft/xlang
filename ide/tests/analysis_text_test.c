#include "analysis/text.h"
#include "analysis/text_span.h"
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#ifdef XLS_COMPILER_XRT
#include <xrt.h>
#endif

static int checks;
#define CHECK(call) do { ++checks; if(!(call)) { fprintf(stderr,"analysis_text_test:%d: %s\n",__LINE__,#call); return 1; } } while(0)
static xls_text_edit edit(size_t sl,size_t sc,size_t el,size_t ec,const char* replacement)
{
    xls_text_edit value={.text=replacement,.length=strlen(replacement),.hasRange=1,
        .start={sl,sc},.end={el,ec}};
    return value;
}

static int compareSingleEdit(const xls_text* base, const xls_text_edit* change, size_t start, size_t end)
{
    const char* before=xlsTextData(base);
    size_t size=xlsTextSize(base),suffix=size-end;
    char expected[192];
    CHECK(start+change->length+suffix<sizeof(expected));
    memcpy(expected,before,start);
    memcpy(expected+start,change->text,change->length);
    memcpy(expected+start+change->length,before+end,suffix);
    size_t expectedSize=start+change->length+suffix;
    xls_text* fresh=xlsTextCreate(expected,expectedSize,sizeof(expected),NULL);
    xls_text* actual=xlsTextApply(base,change,1,sizeof(expected),NULL);
    CHECK(fresh && actual && xlsTextSize(actual)==expectedSize && !memcmp(xlsTextData(actual),expected,expectedSize));
    CHECK(xlsTextLines(fresh)==xlsTextLines(actual));
    for(size_t offset=0;offset<=expectedSize;++offset) {
        xls_position a,b;int valid=xlsTextPosition(fresh,offset,&a);
        CHECK(valid==xlsTextPosition(actual,offset,&b));
        if(valid)CHECK(a.line==b.line && a.character==b.character);
    }
    xlsTextRelease(fresh);xlsTextRelease(actual);
    return 0;
}

static int newlineEdits(void)
{
    const char alphabet[]="x\r\n";
    char source[6],insert[4];
    for(unsigned count=0,span=1;count<6;++count,span*=3)for(unsigned mask=0;mask<span;++mask) {
        for(unsigned i=0,n=mask;i<count;++i,n/=3)source[i]=alphabet[n%3];
        xls_text* base=xlsTextCreate(source,count,192,NULL);CHECK(base);
        for(size_t start=0;start<=count;++start)for(size_t end=start;end<=count;++end) {
            xls_position a,b;
            if(!xlsTextPosition(base,start,&a) || !xlsTextPosition(base,end,&b))continue;
            for(unsigned width=0,variants=1;width<4;++width,variants*=3)for(unsigned code=0;code<variants;++code) {
                for(unsigned i=0,n=code;i<width;++i,n/=3)insert[i]=alphabet[n%3];
                xls_text_edit change={.text=insert,.length=width,.hasRange=1,.start=a,.end=b};
                CHECK(!compareSingleEdit(base,&change,start,end));
            }
        }
        xlsTextRelease(base);
    }
    const char* unicode="\xef\xbb\xbf" "中\r\n😀\r" "α\n终\r\n";
    xls_text* base=xlsTextCreate(unicode,strlen(unicode),192,NULL);CHECK(base);
    for(size_t start=0;start<=strlen(unicode);++start)for(size_t end=start;end<=strlen(unicode);++end) {
        xls_position a,b;
        if(!xlsTextPosition(base,start,&a) || !xlsTextPosition(base,end,&b))continue;
        xls_text_edit change=edit(a.line,a.character,b.line,b.character,"\n新😀\r");
        CHECK(!compareSingleEdit(base,&change,start,end));
    }
    xlsTextRelease(base);
    return 0;
}

static int batchLineIndexes(void)
{
    const char* original="top\rπ\r\n😀 tail\nend\n";
    const char* expected="top\r\nα\r\n😀 中\nlast\nfinish\n";
    xls_text_edit changes[]={edit(3,0,3,3,"last\nline"),edit(2,2,2,7," 中"),
        edit(1,0,1,0,"\n"),edit(1,0,1,1,"α"),edit(4,0,4,4,"finish")};
    enum xls_text_error error;
    xls_text* base=xlsTextCreate(original,strlen(original),4096,&error);
    xls_text* fresh=xlsTextCreate(expected,strlen(expected),4096,&error);
    CHECK(base && fresh);
    xls_text* result=xlsTextApply(base,changes,sizeof(changes)/sizeof(*changes),4096,&error);
    CHECK(result && error==XLS_TEXT_OK && !strcmp(xlsTextData(result),expected));
    CHECK(xlsTextLines(result)==xlsTextLines(fresh));
    for(size_t offset=0;offset<=strlen(expected);++offset) {
        xls_position a,b;
        int valid=xlsTextPosition(fresh,offset,&a);
        CHECK(valid==xlsTextPosition(result,offset,&b));
        if(valid)CHECK(a.line==b.line && a.character==b.character);
    }
    changes[4]=edit(2,1,2,2,"invalid");
    CHECK(!xlsTextApply(base,changes,sizeof(changes)/sizeof(*changes),4096,&error) && error==XLS_TEXT_RANGE);
    CHECK(!strcmp(xlsTextData(base),original));
    xlsTextRelease(base);xlsTextRelease(fresh);xlsTextRelease(result);
    return 0;
}

static int asciiCoordinateBoundaries(void)
{
    const char suffix[]="😀123456789abcdef\r\n\txyz\n";
    char source[96];
    memcpy(source,"\xef\xbb\xbf",3);
    for(size_t prefix=0;prefix<40;++prefix) {
        memset(source+3,'a',prefix);
        size_t emoji=3+prefix;
        memcpy(source+emoji,suffix,sizeof(suffix)-1);
        size_t length=emoji+sizeof(suffix)-1;
        xls_text* text=xlsTextCreate(source,length,sizeof(source),NULL);
        CHECK(text);
        size_t offset;
        xls_position wire;
        for(size_t col=1;col<=1+prefix;++col) {
            CHECK(xlsTextOffset(text,(xls_position){0,col},&offset) && offset==col+2);
            CHECK(xlsTextPosition(text,offset,&wire) && wire.line==0 && wire.character==col);
        }
        CHECK(!xlsTextOffset(text,(xls_position){0,prefix+2},&offset));
        for(size_t i=1;i<4;++i) CHECK(!xlsTextPosition(text,emoji+i,&wire));
        for(size_t tail=0;tail<=15;++tail) {
            int line,column;
            size_t col=prefix+3+tail;
            CHECK(xlsTextOffset(text,(xls_position){0,col},&offset) && offset==emoji+4+tail);
            CHECK(xlsTextPosition(text,offset,&wire) && wire.line==0 && wire.character==col);
            CHECK(xlsTextCompilerPosition(text,offset,&line,&column) && line==1 && column==(int)(prefix+2+tail));
        }
        CHECK(xlsTextOffset(text,(xls_position){0,SIZE_MAX},&offset) && offset==emoji+19);
        CHECK(!xlsTextPosition(text,offset+1,&wire));
        CHECK(xlsTextPosition(text,offset+2,&wire) && wire.line==1 && wire.character==0);
        CHECK(xlsTextOffset(text,(xls_position){1,4},&offset) && offset==length-1);
        CHECK(xlsTextPosition(text,length,&wire) && wire.line==2 && wire.character==0);
        xlsTextRelease(text);
    }
    return 0;
}

typedef struct diff_cancellation { int checks,stopAt; } diff_cancellation;

static int cancelDiff(void* user)
{
    diff_cancellation* state=user;
    return ++state->checks==state->stopAt;
}

static int blockDiffBoundaries(void)
{
    enum {size=2*65536+37};
    static char left[size],right[size+2];
    memset(left,'x',size);
    memcpy(right,left,size);
    xls_text_span span;
    CHECK(!xlsTextSpanDiff(left,size,right,size,NULL,NULL,&span) &&
          span.start==size && span.beforeEnd==size && span.afterEnd==size);
    const size_t offsets[]={0,1,63,64,4095,4096,4097,65535,65536,65537,size-4097,size-4096,size-1};
    for(size_t i=0;i<sizeof(offsets)/sizeof(*offsets);++i) {
        size_t at=offsets[i];
        right[at]='y';
        CHECK(xlsTextSpanDiff(left,size,right,size,NULL,NULL,&span)==1 &&
              span.start==at && span.beforeEnd==at+1 && span.afterEnd==at+1);
        right[at]='x';
    }
    const size_t at=65535;
    memcpy(left+at,"😀",4);
    memcpy(right+at,"😁",4);
    CHECK(xlsTextSpanDiff(left,size,right,size,NULL,NULL,&span)==1 &&
          span.start==at && span.beforeEnd==at+4 && span.afterEnd==at+4);
    memcpy(right+at,"\xf1\x9f\x98\x80",4);
    CHECK(xlsTextSpanDiff(left,size,right,size,NULL,NULL,&span)==1 &&
          span.start==at && span.beforeEnd==at+4 && span.afterEnd==at+4);
    memset(left+at,'x',4);
    memset(right+at,'x',4);
    memcpy(left+at,"\r\n",2);
    memcpy(right+at,"\rX",2);
    CHECK(xlsTextSpanDiff(left,size,right,size,NULL,NULL,&span)==1 &&
          span.start==at && span.beforeEnd==at+2 && span.afterEnd==at+2);
    memcpy(right+at,"X\n",2);
    CHECK(xlsTextSpanDiff(left,size,right,size,NULL,NULL,&span)==1 &&
          span.start==at && span.beforeEnd==at+2 && span.afterEnd==at+2);
    memset(left+at,'x',2);
    memset(right+at,'x',2);

    right[65536]='y';
    for(int stop=1;stop<=3;++stop) {
        diff_cancellation state={.stopAt=stop};
        span=(xls_text_span){7,11,13};
        CHECK(xlsTextSpanDiff(left,size,right,size,cancelDiff,&state,&span)==-1 &&
              state.checks==stop && span.start==7 && span.beforeEnd==11 && span.afterEnd==13);
    }
    diff_cancellation state={.stopAt=4};
    CHECK(xlsTextSpanDiff(left,size,right,size,cancelDiff,&state,&span)==1 &&
          state.checks==3 && span.start==65536 && span.beforeEnd==65537 && span.afterEnd==65537);
    right[65536]='x';
    memmove(right+4098,right+4096,size-4096);
    memcpy(right+4096,"yz",2);
    CHECK(xlsTextSpanDiff(left,size,right,size+2,NULL,NULL,&span)==1 &&
          span.start==4096 && span.beforeEnd==4096 && span.afterEnd==4098);
    return 0;
}

#ifdef XLS_COMPILER_XRT
typedef struct digest_reader {
    xls_text* current;
    const xls_text* previous;
    const unsigned char* expected;
    xatomic32* start;
    int okay;
} digest_reader;

static int32 readDigest(void* user)
{
    digest_reader* reader=user;
    while(!xrtAtomic32Load(reader->start,XMEMORY_ACQUIRE))xrtThreadYield();
    unsigned char digest[32];
    reader->okay=xlsTextOverlayDigest(reader->current,reader->previous,digest) &&
        !memcmp(digest,reader->expected,sizeof(digest));
    return 0;
}

static int overlayDigests(void)
{
    enum { chunk=65536, length=3*chunk+17 };
    char* body=xrtMalloc(length+3);
    CHECK(body);
    memcpy(body,"\xef\xbb\xbf",3);
    for(size_t i=3;i<length+3;++i)body[i]=(char)('a'+i%26);
    xls_text* previous=xlsTextCreate(body,length+3,length+3,NULL);
    CHECK(previous);
    unsigned char expected[32],digest[32];
    CHECK(xrtSha256(body+3,length,expected));
    CHECK(xlsTextOverlayDigest(previous,NULL,digest) && !memcmp(digest,expected,32));
    size_t positions[]={0,chunk-1,chunk,chunk+1,2*chunk,length-1};
    size_t lengths[]={0,chunk-1,chunk,chunk+1,2*chunk,length};
    for(size_t i=0;i<sizeof(positions)/sizeof(*positions);++i) {
        size_t changed=positions[i]+3;char original=body[changed];body[changed]='!';
        for(size_t j=0;j<sizeof(lengths)/sizeof(*lengths);++j) {
            size_t used=lengths[j];
            for(size_t skip=0;skip<=3;skip+=3) {
                xls_text* fresh=xlsTextCreate(body+skip,used+3-skip,length+3,NULL);
                CHECK(fresh && xrtSha256(body+3,used,expected));
                size_t charge=xlsTextStorageBytes(fresh);
                CHECK(xlsTextOverlayDigest(fresh,previous,digest) && !memcmp(digest,expected,32));
                CHECK(charge==xlsTextStorageBytes(fresh) &&
                    xlsTextOverlayDigest(fresh,NULL,digest) && !memcmp(digest,expected,32));
                xlsTextRelease(fresh);
            }
        }
        body[changed]=original;
    }
    body[length+2]='!';
    xls_text* fresh=xlsTextCreate(body+3,length,length,NULL);
    CHECK(fresh && xrtSha256(body+3,length,expected));
    digest_reader readers[4];xthread* threads[4];xatomic32 start;
    xrtAtomic32Init(&start,0);
    size_t launched=0;
    for(;launched<4;++launched) {
        readers[launched]=(digest_reader){fresh,previous,expected,&start,0};
        threads[launched]=xrtThreadCreate(readDigest,&readers[launched],0);
        if(!threads[launched])break;
    }
    xrtAtomic32Store(&start,1,XMEMORY_RELEASE);
    int okay=launched==4;
    for(size_t i=0;i<launched;++i) {
        if(xrtThreadWait(threads[i])!=XWAIT_OK || !readers[i].okay)okay=0;
        xrtThreadDestroy(threads[i]);
    }
    CHECK(okay);
    xlsTextRelease(previous);xlsTextRelease(fresh);xrtFree(body);
    return 0;
}

typedef struct digest_poll { unsigned calls,stopOn; } digest_poll;
static int stopDigest(void* user)
{
    digest_poll* poll=user;
    return ++poll->calls==poll->stopOn;
}

static int normalizedDigests(void)
{
    enum { prefix=65535 };
    const char suffix[]="\r\n中\r😀\n\r";
    const char normalized[]="\n中\n😀\n\n";
    char* body=xrtMalloc(prefix+sizeof(suffix));
    CHECK(body);
    memset(body,'a',prefix);memcpy(body,"\xef\xbb\xbf",3);
    memcpy(body+prefix,suffix,sizeof(suffix));
    xls_text* text=xlsTextCreate(body,prefix+sizeof(suffix)-1,prefix+sizeof(suffix),NULL);
    CHECK(text);
    size_t charge=xlsTextStorageBytes(text);
    xls_normalized_digest actual={.size=17};
    digest_poll poll={.stopOn=3};
    CHECK(!xlsTextNormalizedDigest(text,&actual,stopDigest,&poll) && actual.size==17 && poll.calls==3);
    memcpy(body+prefix,normalized,sizeof(normalized));
    size_t length=prefix+sizeof(normalized)-1;
    unsigned char expected[32];
    CHECK(xrtSha256(body,length,expected));
    poll=(digest_poll){0};
    CHECK(xlsTextNormalizedDigest(text,&actual,stopDigest,&poll) && poll.calls>3 &&
          actual.size==length && !memcmp(actual.sha256,expected,sizeof(expected)));
    poll=(digest_poll){0};
    CHECK(xlsTextNormalizedDigest(text,&actual,stopDigest,&poll) && poll.calls==1 &&
          actual.size==length && !memcmp(actual.sha256,expected,sizeof(expected)) && charge==xlsTextStorageBytes(text));
    poll=(digest_poll){.stopOn=1};
    CHECK(!xlsTextNormalizedDigest(text,&actual,stopDigest,&poll) && poll.calls==1);
    xlsTextRelease(text);xrtFree(body);

    text=xlsTextCreate("",0,64,NULL);
    CHECK(text && xrtSha256("",0,expected) && xlsTextNormalizedDigest(text,&actual,NULL,NULL) &&
          !actual.size && !memcmp(actual.sha256,expected,sizeof(expected)));
    xlsTextRelease(text);
    return 0;
}
#endif

int main(void)
{
#ifdef XLS_COMPILER_XRT
    CHECK(!overlayDigests());
    CHECK(!normalizedDigests());
#endif
    enum xls_text_error error=XLS_TEXT_OK;
    const char* original="a😀中\r\nxy\n";
    xls_text* base=xlsTextCreate(original,strlen(original),4096,&error);
    size_t offset=999;
    CHECK(base && error==XLS_TEXT_OK && xlsTextLines(base)==3);
    CHECK(xlsTextOffset(base,(xls_position){0,1},&offset) && offset==1);
    CHECK(xlsTextOffset(base,(xls_position){0,3},&offset) && offset==5);
    CHECK(!xlsTextOffset(base,(xls_position){0,2},&offset));
    CHECK(xlsTextOffset(base,(xls_position){0,999},&offset) && offset==8);
    CHECK(xlsTextOffset(base,(xls_position){2,0},&offset) && offset==strlen(original));
    CHECK(!xlsTextOffset(base,(xls_position){3,0},&offset));
    xls_text_edit change=edit(0,1,0,3,"Q"); change.hasRangeLength=1; change.rangeLength=2;
    xls_text* value=xlsTextApply(base,&change,1,4096,&error);
    CHECK(value && !strcmp(xlsTextData(value),"aQ中\r\nxy\n"));
    CHECK(!strcmp(xlsTextData(base),original)); xlsTextRelease(value);
    change.rangeLength=1;
    CHECK(!xlsTextApply(base,&change,1,4096,&error) && error==XLS_TEXT_RANGE);
    xls_text_edit batch[]={edit(0,0,0,1,"hi\n"),edit(1,0,1,2,"Z")};
    value=xlsTextApply(base,batch,2,4096,&error);
    CHECK(value && !strcmp(xlsTextData(value),"hi\nZ中\r\nxy\n") && xlsTextLines(value)==4);
    xlsTextRelease(value);
    batch[1]=edit(1,1,1,2,"Z");
    CHECK(!xlsTextApply(base,batch,2,4096,&error) && error==XLS_TEXT_RANGE);
    CHECK(!strcmp(xlsTextData(base),original));
    change=edit(0,4,1,1,""); change.hasRangeLength=1; change.rangeLength=3;
    value=xlsTextApply(base,&change,1,4096,&error);
    CHECK(value && !strcmp(xlsTextData(value),"a😀中y\n")); xlsTextRelease(value);
    change=edit(0,3,0,1,"");
    CHECK(!xlsTextApply(base,&change,1,4096,&error) && error==XLS_TEXT_RANGE);
    change=edit(0,0,0,0,"too long");
    CHECK(!xlsTextApply(base,&change,1,strlen(original),&error) && error==XLS_TEXT_LIMIT);
    change=edit(0,0,0,0,"\xc0\x80");
    CHECK(!xlsTextApply(base,&change,1,4096,&error) && error==XLS_TEXT_ENCODING);
    change=(xls_text_edit){.text="a\0b",.length=3};
    CHECK(!xlsTextApply(base,&change,1,4096,&error) && error==XLS_TEXT_ENCODING);
    CHECK(!xlsTextApply(base,&change,1025,4096,&error) && error==XLS_TEXT_LIMIT);
    value=xlsTextApply(base,NULL,0,4096,&error);
    CHECK(value==base); xlsTextRelease(value);
    xls_text_edit mixed[]={{.text="first\nsecond",.length=12},edit(1,0,1,6,"下一行")};
    value=xlsTextApply(base,mixed,2,4096,&error);
    CHECK(value && !strcmp(xlsTextData(value),"first\n下一行")); xlsTextRelease(value);
    xlsTextRelease(base);
    base=xlsTextCreate("a\nb",3,4096,&error);
    change=edit(0,1,0,1,"\r"); value=xlsTextApply(base,&change,1,4096,&error);
    CHECK(value && !strcmp(xlsTextData(value),"a\r\nb") && xlsTextLines(value)==2);
    xlsTextRelease(base); base=value;
    change=edit(0,1,1,0,""); value=xlsTextApply(base,&change,1,4096,&error);
    CHECK(value && !strcmp(xlsTextData(value),"ab") && xlsTextLines(value)==1);
    xlsTextRelease(base); xlsTextRelease(value);
    base=xlsTextCreate(NULL,0,0,&error);
    CHECK(base && xlsTextLines(base)==1 && !xlsTextSize(base));
    change=(xls_text_edit){.text="",.length=0}; value=xlsTextApply(base,&change,1,0,&error);
    CHECK(value && !xlsTextSize(value)); xlsTextRelease(base); xlsTextRelease(value);
    CHECK(!xlsTextCreate("\xed\xa0\x80",3,4096,&error) && error==XLS_TEXT_ENCODING);
    base=xlsTextCreate("\xef\xbb\xbf中\rZ",8,4096,&error);
    CHECK(base && xlsTextLines(base)==2);
    CHECK(xlsTextOffset(base,(xls_position){0,1},&offset) && offset==3);
    CHECK(xlsTextOffset(base,(xls_position){1,0},&offset) && offset==7);
    xlsTextRelease(base);

    const char* coordinates="\xef\xbb\xbf" "a😀中\r\nZ\rα\n";
    base=xlsTextCreate(coordinates,strlen(coordinates),4096,&error);
    CHECK(base && xlsTextLines(base)==4);
    const int compilerLines[]={0,0,0,1,1,0,0,0,1,0,0,1,0,2,2,3,0,3,4,0};
    const int compilerColumns[]={0,0,0,1,2,0,0,0,3,0,0,4,0,1,2,1,0,2,1,0};
    const int wireColumns[]={0,-1,-1,1,2,-1,-1,-1,4,-1,-1,5,-1,0,1,0,-1,1,0,-1};
    CHECK(strlen(coordinates)+2==sizeof(compilerLines)/sizeof(*compilerLines));
    for(size_t i=0;i<sizeof(compilerLines)/sizeof(*compilerLines);++i){
        int line=-1,column=-1;
        CHECK(xlsTextCompilerPosition(base,i,&line,&column)==(compilerLines[i]!=0));
        CHECK(line==(compilerLines[i] ? compilerLines[i] : -1) && column==(compilerColumns[i] ? compilerColumns[i] : -1));
        xls_position wire;
        CHECK(xlsTextPosition(base,i,&wire)==(wireColumns[i]>=0));
        if(wireColumns[i]>=0) CHECK(wire.line==(compilerLines[i] ? (size_t)compilerLines[i]-1 : 0) && wire.character==(size_t)wireColumns[i]);
    }
    xlsTextRelease(base);

    /* Differential edit replay: compare each retained snapshot to an independent
       flat reference, including growth, shrink, replacement and empty sources. */
    char reference[4096]="seed",next[4096]; uint32_t random=17;
    base=xlsTextCreate(reference,strlen(reference),4095,&error);
    for(int i=0;i<500;++i) {
        size_t size=strlen(reference);
        random=random*1664525u+1013904223u; size_t start=random%(size+1);
        random=random*1664525u+1013904223u; size_t end=start+random%(size-start+1);
        random=random*1664525u+1013904223u; size_t inserted=random%7;
        const char* letters="abcdef";
        memcpy(next,reference,start); memcpy(next+start,letters,inserted);
        memcpy(next+start+inserted,reference+end,size-end+1);
        change=edit(0,start,0,end,""); change.text=letters; change.length=inserted;
        value=xlsTextApply(base,&change,1,4095,&error);
        CHECK(value && !strcmp(xlsTextData(base),reference) && !strcmp(xlsTextData(value),next));
        CHECK(xlsTextSize(value)==strlen(next) && xlsTextLines(value)==1);
        xlsTextRelease(base); base=value; strcpy(reference,next);
    }
    xlsTextRelease(base);
    CHECK(!newlineEdits());
    CHECK(!batchLineIndexes());
    CHECK(!asciiCoordinateBoundaries());
    CHECK(!blockDiffBoundaries());
    printf("analysis_text_test passed: %d checks; immutable XRT-backed snapshots, ordered atomic UTF-16 edits, Unicode/CRLF/BOM, bounds and flat snapshot parity.\n",checks);
    return 0;
}
