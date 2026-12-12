#include "protocol/document_sync.h"
#include "protocol/input_state.h"
#include "analysis/text.h"
#include <stdio.h>
#include <string.h>

static int checks;
#define CHECK(call) do { ++checks; if(!(call)) { fprintf(stderr,"document_sync_test:%d: %s\n",__LINE__,#call); return 1; } } while(0)
typedef struct received { const char* method; xvalue* params; } received;
typedef struct sink { xarray messages; size_t calls,failAt; } sink;
static xstrview sv(const char* text) { return (xstrview){text,strlen(text)}; }
static const xvalue* get(const xvalue* value,const char* name) { return xrtValueObjectGet(value,sv(name)); }
static int number(const xvalue* value) { int64 n=-1; xrtValueGetInt(value,&n); return (int)n; }
static int stringIs(const xvalue* value,const char* text)
{ xstrview view={0}; return xrtValueGetString(value,&view) && view.Size==strlen(text) && !memcmp(view.Data,text,view.Size); }
static int emit(void* user,const char* method,const xvalue* params)
{
    sink* target=user; ++target->calls;
    if(target->failAt && target->calls==target->failAt) return 0;
    received message={method,xrtValueRetain((xvalue*)params)};
    if(xrtArrayPush(&target->messages,&message)) return 1;
    xrtValueRelease(message.params); return 0;
}
static void clear(sink* target)
{
    for(size_t i=0;i<target->messages.Count;++i) xrtValueRelease(((received*)xrtArrayGet(&target->messages,i))->params);
    xrtArrayClear(&target->messages); target->calls=0; target->failAt=0;
}
static received* message(sink* target,size_t at) { return xrtArrayGet(&target->messages,at); }
static int ignore(void* user,const char* method,const xvalue* params) { (void)user;(void)method;(void)params;return 1; }
static int monotonic(void)
{
 xls_sync* sync=xlsSyncCreateMonotonic(2);xls_sync_binding binding={0};
 xls_sync_document docs[]={{"file:///one.xl","one",3,1,1},{"file:///two.xl","two",3,2,1}};
 CHECK(sync && !xlsSyncBindingAt(NULL,0,&binding) && !binding.uri && xlsSyncUpdate(sync,docs,2,ignore,NULL));
 CHECK(xlsSyncVersion(sync,docs[0].uri)==1 && xlsSyncVersion(sync,docs[1].uri)==2 && xlsSyncBindingAt(sync,1,&binding) && binding.identity==2 && binding.revision==1 && binding.version==2 && !strcmp(binding.uri,docs[1].uri));
 CHECK(!xlsSyncBindingAt(sync,2,&binding) && !binding.uri && !xlsSyncBindingAt(sync,0,NULL));
 xls_sync* clone=xlsSyncClone(sync);xls_text* original=xlsSyncRetainText(sync,docs[0].uri,1);CHECK(clone && original);
 docs[0].text="ONE";docs[0].revision=2;xls_sync_document duplicate[]={docs[0],docs[0]};
 CHECK(!xlsSyncUpdate(sync,duplicate,2,ignore,NULL) && xlsSyncVersion(sync,docs[0].uri)==1);
 CHECK(xlsSyncUpdate(sync,docs,2,ignore,NULL) && xlsSyncVersion(sync,docs[0].uri)==3 && xlsSyncVersion(sync,docs[1].uri)==2);
 CHECK(xlsSyncUpdate(clone,docs,2,ignore,NULL) && xlsSyncVersion(clone,docs[0].uri)==3);
 CHECK(xlsSyncUpdate(sync,docs+1,1,ignore,NULL) && !xlsSyncVersion(sync,docs[0].uri));
 docs[0].identity=3;docs[0].revision=1;CHECK(xlsSyncUpdate(sync,docs,2,ignore,NULL) && xlsSyncVersion(sync,docs[0].uri)==4);
 ++docs[0].revision;CHECK(xlsSyncUpdate(sync,docs,2,ignore,NULL) && xlsSyncVersion(sync,docs[0].uri)==4 && xlsSyncBindingAt(sync,0,&binding) && binding.identity==3 && binding.revision==2);
 CHECK(xlsSyncUpdate(sync,NULL,0,ignore,NULL) && xlsSyncUpdate(sync,docs,2,ignore,NULL) && xlsSyncVersion(sync,docs[0].uri)==5 && xlsSyncVersion(sync,docs[1].uri)==6);
 xlsSyncDestroy(sync);xlsSyncDestroy(clone);CHECK(!strcmp(xlsTextData(original),"one"));xlsTextRelease(original);return 0;
}
typedef struct clone_job { xls_sync* sync;int failed; } clone_job;
static int32 updateClone(ptr user)
{
    clone_job* job=user;
    for(int i=0;i<128;++i) {
        const char* text=i%2 ? "second😀" : "first中";
        xls_sync_document document={"file:///clone.xl",text,strlen(text),1,(uint64_t)i+2};
        if(!xlsSyncUpdate(job->sync,&document,1,ignore,NULL) || xlsSyncVersion(job->sync,document.uri)!=i+2) {job->failed=1;break;}
    }
    xlsSyncDestroy(job->sync);job->sync=NULL;return 0;
}
static int clones(void)
{
    CHECK(!xlsSyncClone(NULL));
    xls_sync* base=xlsSyncCreate(2);xls_sync_document document={"file:///clone.xl","original",8,1,1};
    CHECK(base && xlsSyncUpdate(base,&document,1,ignore,NULL));
    xls_sync* copy=xlsSyncClone(base);xls_text* lease=xlsSyncRetainText(base,document.uri,1);
    xls_text* shared=xlsSyncRetainText(copy,document.uri,1);CHECK(copy && lease && shared==lease);xlsTextRelease(shared);
    document.text="changed";document.length=7;++document.revision;
    CHECK(xlsSyncUpdate(copy,&document,1,ignore,NULL) && xlsSyncVersion(base,document.uri)==1 && xlsSyncVersion(copy,document.uri)==2);
    xls_sync_stats a={0},b={0};xlsSyncStats(base,&a);xlsSyncStats(copy,&b);CHECK(a.opens==1 && !a.changes && b.opens==1 && b.changes==1);
    xlsSyncDestroy(copy);
    clone_job jobs[4]={0};xthread* threads[4]={0};
    for(size_t i=0;i<4;++i) {jobs[i].sync=xlsSyncClone(base);CHECK(jobs[i].sync);}
    for(size_t i=0;i<4;++i) {threads[i]=xrtThreadCreate(updateClone,jobs+i,0);CHECK(threads[i]);}
    xlsSyncDestroy(base);
    for(size_t i=0;i<4;++i) {xrtThreadWait(threads[i]);xrtThreadDestroy(threads[i]);CHECK(!jobs[i].failed && !jobs[i].sync);}
    CHECK(!strcmp(xlsTextData(lease),"original"));xlsTextRelease(lease);return 0;
}

int main(void)
{
    if(monotonic()) return 1;
    CHECK(!clones());
    char digest[65],before[65],after[65]; size_t online=99;
    CHECK(!xlsSyncInputState(NULL,digest,&online) && !digest[0] && !online);
    CHECK(xlsInputStateDigest(NULL,0,digest) && !strcmp(digest,"b921fd41e71c0d4301ca5fcff0631d82b415d5216ad0648d155596afd3142067"));
    xls_input_state_item rows[2]={{.version=1},{.version=1}},reverse[2];
    CHECK(xlsInputStateUri("file:///main.xl",rows[0].uri) && xlsInputStateUri("file:///dep.xl",rows[1].uri));
    CHECK(xlsInputStateDigest(rows,2,digest) && !strcmp(digest,"495a61994539cece6c67ea32669461df6122d79f565af90d8e33ef8e7160984a"));
    reverse[0]=rows[1]; reverse[1]=rows[0];
    CHECK(xlsInputStateDigest(reverse,2,after) && !strcmp(digest,after));
    rows[0].version=2;
    CHECK(xlsInputStateDigest(rows,2,digest) && !strcmp(digest,"05450fd3dc719fa85bf6801f72bfa480b242770943f969155fa7627ba9aed31d"));
    rows[1]=rows[0]; rows[1].version=3;
    CHECK(!xlsInputStateDigest(rows,2,digest) && !digest[0]);
    CHECK(!xlsInputStateDigest(rows,65,digest) && !digest[0]);
    CHECK(!xlsInputStateDigest(NULL,1,digest) && !digest[0] && !xlsInputStateDigest(rows,1,NULL));
    CHECK(xlsInputStateUri("file:///empty.xl",rows[0].uri)); rows[0].version=INT32_MIN;
    CHECK(xlsInputStateDigest(rows,1,digest) && !strcmp(digest,"8522ee717975455d221e80beedc1ce8f7c05016cbaac7a09cc09e6cb67004186"));
    CHECK(!xlsInputStateUri(NULL,rows[0].uri) && !xlsInputStateUri("",rows[0].uri) && !xlsInputStateUri("\xc0\x80",rows[0].uri) && !xlsInputStateUri("x",NULL));
    sink target={0}; CHECK(xrtArrayInit(&target.messages,sizeof(received)));
    xls_sync* sync=xlsSyncCreate(2); CHECK(sync && !xlsSyncCreate(0));
    CHECK(xlsSyncInputState(sync,digest,&online) && !online && !strcmp(digest,"b921fd41e71c0d4301ca5fcff0631d82b415d5216ad0648d155596afd3142067"));
    const char *a="A😀Z\r\n",*b="dependency\n",*updated="A😁Z\r\n";
    xls_sync_document docs[]={{"file:///main.xl",a,strlen(a),1,1},{"file:///dep.xl",b,strlen(b),2,1}};
    CHECK(xlsSyncUpdate(sync,docs,2,emit,&target) && target.messages.Count==2);
    CHECK(!strcmp(message(&target,0)->method,"textDocument/didOpen") && xlsSyncVersion(sync,docs[0].uri)==1);
    xls_text* lease=xlsSyncRetainText(sync,docs[0].uri,1);
    xls_text* sameLease=xlsSyncRetainText(sync,docs[0].uri,1);
    CHECK(lease && sameLease==lease && !strcmp(xlsTextData(lease),a));xlsTextRelease(sameLease);
    CHECK(!xlsSyncRetainText(NULL,docs[0].uri,1) && !xlsSyncRetainText(sync,NULL,1) && !xlsSyncRetainText(sync,docs[0].uri,0));
    CHECK(!xlsSyncRetainText(sync,"file:///absent.xl",1) && !xlsSyncRetainText(sync,docs[0].uri,2));
    CHECK(stringIs(get(get(message(&target,0)->params,"textDocument"),"text"),a));
    CHECK(xlsSyncInputState(sync,before,&online) && online==2 && !strcmp(before,"495a61994539cece6c67ea32669461df6122d79f565af90d8e33ef8e7160984a"));
    xls_sync_document reordered[2]={docs[1],docs[0]};
    CHECK(xlsSyncUpdate(sync,reordered,2,emit,&target) && target.messages.Count==2 && xlsSyncInputState(sync,after,&online) && !strcmp(before,after));
    clear(&target);
    CHECK(xlsSyncUpdate(sync,docs,2,emit,&target) && !target.calls);
    docs[0].text=updated; docs[0].length=strlen(updated); ++docs[0].revision;
    CHECK(xlsSyncUpdate(sync,docs,2,emit,&target) && target.messages.Count==1 && xlsSyncVersion(sync,docs[0].uri)==2);
    CHECK(!xlsSyncRetainText(sync,docs[0].uri,1) && !strcmp(xlsTextData(lease),a));
    sameLease=xlsSyncRetainText(sync,docs[0].uri,2);CHECK(sameLease && sameLease!=lease && !strcmp(xlsTextData(sameLease),updated));xlsTextRelease(sameLease);
    CHECK(xlsSyncInputState(sync,after,&online) && online==2 && !strcmp(after,"05450fd3dc719fa85bf6801f72bfa480b242770943f969155fa7627ba9aed31d"));
    received* delta=message(&target,0);
    CHECK(!strcmp(delta->method,"textDocument/didChange"));
    const xvalue* change=xrtValueArrayGet(get(delta->params,"contentChanges"),0);
    CHECK(stringIs(get(change,"text"),"😁") && !get(change,"rangeLength"));
    CHECK(number(get(get(get(change,"range"),"start"),"character"))==1);
    CHECK(number(get(get(get(change,"range"),"end"),"character"))==3);
    xls_sync_stats stats; xlsSyncStats(sync,&stats);
    CHECK(stats.opens==2 && stats.changes==1 && !stats.closes && stats.textBytes==strlen(a)+strlen(b)+4);
    clear(&target); ++docs[0].revision;
    CHECK(xlsSyncUpdate(sync,docs,2,emit,&target) && !target.calls && xlsSyncVersion(sync,docs[0].uri)==2);
    CHECK(xlsSyncInputState(sync,digest,&online) && !strcmp(digest,after));
    xls_sync_document invalid=docs[0];
    invalid.text="A\xf0\x9fZ\r\n"; invalid.length=strlen(invalid.text); ++invalid.revision;
    CHECK(!xlsSyncUpdate(sync,&invalid,1,emit,&target) && !target.calls && xlsSyncVersion(sync,docs[0].uri)==2);
    CHECK(xlsSyncInputState(sync,digest,&online) && online==2 && !strcmp(digest,after));
    docs[0].identity=99;
    CHECK(xlsSyncUpdate(sync,docs,2,emit,&target) && target.messages.Count==2 && xlsSyncVersion(sync,docs[0].uri)==1);
    CHECK(xlsSyncInputState(sync,digest,&online) && !strcmp(digest,before)); /* bindings alone deliberately exclude body/model identity */
    CHECK(!strcmp(message(&target,0)->method,"textDocument/didClose") && !strcmp(message(&target,1)->method,"textDocument/didOpen"));
    clear(&target);
    CHECK(xlsSyncUpdate(sync,docs,1,emit,&target) && target.messages.Count==1 && !xlsSyncVersion(sync,docs[1].uri));
    CHECK(stringIs(get(get(message(&target,0)->params,"textDocument"),"uri"),docs[1].uri));
    clear(&target);
    docs[1]=docs[0];
    CHECK(!xlsSyncUpdate(sync,docs,2,emit,&target) && !target.calls && xlsSyncVersion(sync,docs[0].uri)==1);
    docs[1]=(xls_sync_document){"file:///bad.xl","\xc0\x80",2,3,1};
    CHECK(!xlsSyncUpdate(sync,docs,2,emit,&target) && !target.calls && xlsSyncVersion(sync,docs[0].uri)==1);
    docs[1]=(xls_sync_document){"file:///bad.xl","x",8u*1024u*1024u+1,3,1};
    CHECK(!xlsSyncUpdate(sync,docs,2,emit,&target) && !target.calls);
    CHECK(!xlsSyncUpdate(sync,docs,65,emit,&target) && !target.calls);
    CHECK(xlsSyncUpdate(sync,NULL,0,emit,&target) && target.messages.Count==1 && !xlsSyncVersion(sync,docs[0].uri));
    CHECK(!xlsSyncRetainText(sync,docs[0].uri,1) && !strcmp(xlsTextData(lease),a));
    clear(&target); xlsSyncDestroy(sync);

    sync=xlsSyncCreate(1); docs[0]=(xls_sync_document){"file:///main.xl",a,strlen(a),1,1};
    CHECK(sync && xlsSyncUpdate(sync,docs,1,emit,&target)); clear(&target);
    docs[0].text=updated; ++docs[0].revision;
    CHECK(xlsSyncUpdate(sync,docs,1,emit,&target) && target.messages.Count==1);
    change=xrtValueArrayGet(get(message(&target,0)->params,"contentChanges"),0);
    CHECK(!get(change,"range") && stringIs(get(change,"text"),updated));
    xlsSyncDestroy(sync); clear(&target);

    sync=xlsSyncCreate(2); docs[1]=(xls_sync_document){"file:///dep.xl",b,strlen(b),2,1};
    target.failAt=2;
    CHECK(!xlsSyncUpdate(sync,docs,2,emit,&target) && target.calls==2 && !xlsSyncVersion(sync,docs[0].uri));
    CHECK(!xlsSyncInputState(sync,digest,&online) && !digest[0] && !online);
    CHECK(!xlsSyncClone(sync));
    CHECK(!xlsSyncRetainText(sync,docs[0].uri,1) && !xlsSyncRetainText(sync,docs[0].uri,2));
    clear(&target);
    CHECK(!xlsSyncUpdate(sync,docs,2,emit,&target) && !target.calls);
    xlsSyncDestroy(sync);

    CHECK(!strcmp(xlsTextData(lease),a));xlsTextRelease(lease);

    sync=xlsSyncCreate(2); char uris[64][48]; xls_sync_document many[64];
    for(size_t i=0;i<64;++i) {
        snprintf(uris[i],sizeof(uris[i]),"file:///document-%zu.xl",i);
        many[i]=(xls_sync_document){uris[i],"x",1,(uint64_t)i+1,1};
    }
    CHECK(sync && xlsSyncUpdate(sync,many,64,emit,&target) && target.messages.Count==64);
    CHECK(xlsSyncInputState(sync,before,&online) && online==64);
    clear(&target);
    CHECK(xlsSyncUpdate(sync,many,64,emit,&target) && !target.calls);
    CHECK(xlsSyncInputState(sync,after,&online) && online==64 && !strcmp(before,after));
    CHECK(xlsSyncUpdate(sync,NULL,0,emit,&target) && target.messages.Count==64);
    clear(&target); xlsSyncDestroy(sync);

    const char* cases[]={"","a","a\r\nb","a\nb","a\rb","a😀b","a😁b","中\n尾","\xef\xbb\xbf中","a\r","a\r\n","abcdef"};
    for(size_t i=0;i<sizeof(cases)/sizeof(*cases);++i) for(size_t j=0;j<sizeof(cases)/sizeof(*cases);++j) {
        xls_text* old=xlsTextCreate(cases[i],strlen(cases[i]),4096,NULL);
        xls_text* next=xlsTextCreate(cases[j],strlen(cases[j]),4096,NULL);
        xls_text_edit edit={0}; int changed=xlsTextDiff(old,next,&edit);
        CHECK(old && next && changed==(strcmp(cases[i],cases[j])!=0));
        xls_text* applied=xlsTextApply(old,&edit,changed ? 1 : 0,4096,NULL);
        CHECK(applied && !strcmp(xlsTextData(applied),cases[j]) && !strcmp(xlsTextData(old),cases[i]));
        xls_text_edit delta={0};
        xls_text* updated=xlsTextUpdateFromBytes(old,cases[j],strlen(cases[j]),4096,&delta);
        CHECK(updated && (updated!=old)==changed && !strcmp(xlsTextData(updated),cases[j]));
        CHECK(xlsTextLines(updated)==xlsTextLines(next) && delta.hasRange==changed);
        if(changed) {
            CHECK(delta.length==edit.length && !memcmp(delta.text,edit.text,edit.length));
            CHECK(delta.start.line==edit.start.line && delta.start.character==edit.start.character);
            CHECK(delta.end.line==edit.end.line && delta.end.character==edit.end.character);
        }
        for(size_t at=0;at<=strlen(cases[j]);++at) {
            xls_position actual={0},expected={0};
            int valid=xlsTextPosition(next,at,&expected);
            CHECK(xlsTextPosition(updated,at,&actual)==valid);
            if(valid) CHECK(actual.line==expected.line && actual.character==expected.character);
        }
        for(size_t at=0;at<=strlen(cases[i]);++at) {
            xls_position position={0}; size_t offset=999;
            if(xlsTextPosition(old,at,&position)) CHECK(xlsTextOffset(old,position,&offset) && offset==at);
        }
        xlsTextRelease(old); xlsTextRelease(next); xlsTextRelease(applied); xlsTextRelease(updated);
    }
    xls_text* utf8=xlsTextCreate("a😀b",6,4096,NULL);
    const struct {const char* text;size_t length;} invalidBytes[]={
        {"a\0b",3},{"a\xf0\x9f" "b",4},{"a\x80" "b",3},{"a\xed\xa0\x80" "b",5},{"a😀b",4},
    };
    CHECK(utf8);
    for(size_t i=0;i<sizeof(invalidBytes)/sizeof(*invalidBytes);++i) {
        xls_text_edit delta={0};
        CHECK(!xlsTextUpdateFromBytes(utf8,invalidBytes[i].text,invalidBytes[i].length,4096,&delta) && !delta.hasRange);
    }
    xlsTextRelease(utf8);
    clear(&target); xrtArrayUnit(&target.messages);
    printf("document_sync_test passed: %d checks; retained revisions, delta/full modes, Unicode/CRLF alignment, atomic validation, document identity, bounded URI/version receipts and failed transport isolation.\n",checks);
    return 0;
}
