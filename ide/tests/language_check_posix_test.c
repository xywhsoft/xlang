#include "services/language_check.h"
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static unsigned checks;
static const char good[] = "func main(...) as int\n    return 0\nend\n";
static const char bad[] = "func main(...) as int\n    return \"bad\"\nend\n";

#define CHECK(value) do { \
    ++checks; \
    if(!(value)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #value); exit(1); } \
} while(0)

static void path(char out[PATH_MAX], const char* directory, const char* name)
{
    int size = snprintf(out, PATH_MAX, "%s/%s", directory, name);
    CHECK(size > 0 && size < PATH_MAX);
}

static void writeText(const char* name,const char* text)
{
    CHECK(xrtFileWriteAtomic(name,(xbytesview){(const unsigned char*)text,strlen(text)}));
}

static xvalue* field(const xvalue* object,const char* name)
{
    return xrtValueObjectGet(object,(xstrview){name,strlen(name)});
}

static void waitReady(xide_language_check* check)
{
    CHECK(check != NULL);
    double deadline = xrtTimer() + 15;
    char error[512];
    enum xide_check_state state;
    do {
        state = xideLanguageCheckState(check,error,sizeof(error));
        if(state == XIDE_CHECK_RUNNING) xrtSleep(10);
    } while(state == XIDE_CHECK_RUNNING && xrtTimer() < deadline);
    if(state != XIDE_CHECK_READY) fprintf(stderr,"check state %d: %s\n",state,error);
    CHECK(state == XIDE_CHECK_READY);
}

static xvalue* result(xide_language_check* check)
{
    waitReady(check);
    xvalue* value = xideLanguageCheckResult(check);
    CHECK(value != NULL);
    return value;
}

static void verifyStatus(xvalue* value,int version,bool success)
{
    int64 observed;
    bool okay;
    CHECK(xrtValueGetInt(field(value,"version"),&observed) && observed == version);
    CHECK(xrtValueGetBool(field(value,"ok"),&okay) && okay == success);
    xvalue* diagnostics = field(value,"diagnostics");
    CHECK(xrtValueType(diagnostics) == XVALUE_ARRAY);
    CHECK((xrtValueCount(diagnostics) == 0) == success);
}

static void verifySaved(xide_toolchains* tools,const char* compiler,const char* directory,const char* entry)
{
    xide_model_error error = {0};
    const char* sources[] = {good,bad};
    for(int i=0;i<2;++i) {
        writeText(entry,sources[i]);
        xide_language_check* check=xideLanguageCheckStart(tools,compiler,directory,entry,sources[i],i+1,&error);
        xvalue* value=result(check);
        verifyStatus(value,i+1,i==0);
        CHECK(xideLanguageCheckGuardState(check,NULL,0)==XIDE_GUARD_NONE);
        xrtValueRelease(value);
        xideLanguageCheckDestroy(check);
    }
}

static void verifyOverlay(xide_toolchains* tools,const char* compiler,const char* directory,const char* entry)
{
    char dependency[PATH_MAX];
    path(dependency,directory,"dep.xl");
    const char* disk = "\xef\xbb\xbf" "export func value() as int\r\n    return 7\r\nend\r\n";
    const char* overlay = "import dep\nfunc main(...) as int\n    return dep.value()\nend\n";
    writeText(dependency,disk);
    writeText(entry,bad);
    xide_language_snapshot document={entry,overlay,29};
    xide_model_error error={0};
    xide_language_check* check=xideLanguageCheckStartSnapshots(tools,compiler,directory,entry,&document,1,&error);
    xvalue* value=result(check);
    verifyStatus(value,29,true);
    CHECK(!xideLanguageCheckTakeCursorResult(check));
    CHECK(xrtValueCount(field(value,"documents"))==2);
    CHECK(xideLanguageCheckGuardState(check,NULL,0)==XIDE_GUARD_RUNNING);
    size_t bytes=0;
    unsigned char* actual=xrtFileReadAll(entry,&bytes);
    CHECK(actual && bytes==strlen(bad) && !memcmp(actual,bad,bytes));
    xrtFree(actual);
    xrtValueRelease(value);

    writeText(dependency,"export func value() as int\n    return 42\nend\n");
    double deadline=xrtTimer()+8;
    enum xide_guard_state state;
    do {
        state=xideLanguageCheckGuardState(check,NULL,0);
        if(state==XIDE_GUARD_RUNNING) xrtSleep(20);
    } while(state==XIDE_GUARD_RUNNING && xrtTimer()<deadline);
    CHECK(state==XIDE_GUARD_INVALID && !xideLanguageCheckResult(check));
    xideLanguageCheckDestroy(check);
}

static void verifyDecoding(void)
{
    static const unsigned char encoded[]="\xef\xbb\xbf" "中文😀\r\n下一行\r\n";
    xide_model_error error={0};
    xide_text_file file={0};
    CHECK(xideTextFileDecode(encoded,sizeof(encoded)-1,&file,&error));
    CHECK(file.bom && file.eol==XIDE_TEXT_EOL_CRLF && !strcmp(file.text,"中文😀\n下一行\n"));
    CHECK(!xideTextFileDecode((const unsigned char*)"\xc0\xaf",2,&file,&error));
    CHECK(!xideTextFileDecode((const unsigned char*)"A\0B",3,&file,&error));
    CHECK(file.rawLength==sizeof(encoded)-1 && file.bom);
    xideTextFileClear(&file);
}

static void verifyCompletion(xide_toolchains* tools,const char* compiler,const char* directory,const char* entry)
{
    const char* cursor="func main(...) as int\n    int localSymbol = 5\n    return localS\nend\n";
    xide_language_snapshot document={entry,cursor,41};
    xide_model_error error={0};
    xide_language_check* check=xideLanguageCheckStartCompletionSnapshots(
        tools,compiler,directory,entry,&document,1,entry,2,17,&error);
    waitReady(check);
    xvalue* value=xideLanguageCheckTakeCursorResult(check);
    CHECK(value && !xideLanguageCheckTakeCursorResult(check));
    CHECK(xideLanguageCheckGuardState(check,NULL,0)==XIDE_GUARD_RUNNING);
    xevent* retired=xrtEventCreate(false,false);
    CHECK(retired!=NULL);
    xideLanguageCheckWakeOnRetirement(check,retired);
    CHECK(xrtEventWaitFor(retired,0)==XWAIT_TIMEOUT && !xideLanguageCheckWorkerFinished(check));
    xideLanguageCheckCancel(check);
    CHECK(xrtEventWaitFor(retired,XIDE_XRT_TIMEOUT_MS(3000))==XWAIT_OK);
    CHECK(xideLanguageCheckWorkerFinished(check));
    xideLanguageCheckWakeOnRetirement(check,retired);
    CHECK(xrtEventWaitFor(retired,0)==XWAIT_OK);
    xideLanguageCheckDestroy(check);
    xrtEventDestroy(retired);

    xvalue* items=field(value,"items");
    int found=0;
    for(size_t i=0;i<xrtValueCount(items);++i) {
        xstrview label={0};
        if(xrtValueGetString(field(xrtValueArrayGet(items,i),"label"),&label) &&
           label.Size==11 && !memcmp(label.Data,"localSymbol",11))found=1;
    }
    CHECK(found && xrtValueObjectSetNew(value,xrtStrView("queryId"),xrtValueInt(42)));
    xrtValueRelease(value);

    check=xideLanguageCheckStartCompletionSnapshots(tools,compiler,directory,entry,&document,1,entry,2,17,&error);
    waitReady(check);
    xideLanguageCheckCancel(check);
    CHECK(!xideLanguageCheckTakeCursorResult(check));
    xideLanguageCheckDestroy(check);
}

static void verifyCancelledOverlay(xide_toolchains* tools,const char* directory,const char* entry)
{
    static const char script[]=
        "#!/bin/sh\n"
        "if [ \"$1\" = --help ]; then\n"
        "  printf '%s\\n' 'xl check <file> [--json --source-report --source-overlay]'\n"
        "  exit 0\n"
        "fi\n"
        "[ -r \"$7\" ] || exit 2\n"
        "printf '%s\\n' \"$7\" > check-started\n"
        "exec sleep 8\n";
    char compiler[PATH_MAX], started[PATH_MAX];
    path(compiler,directory,"slow-xl");
    path(started,directory,"check-started");
    writeText(compiler,script);
    CHECK(chmod(compiler,0700)==0);
    xide_language_snapshot document={entry,good,71};
    xide_model_error error={0};
    xide_language_check* check=xideLanguageCheckStartSnapshots(tools,compiler,directory,entry,&document,1,&error);
    CHECK(check!=NULL);
    double deadline=xrtTimer()+5;
    while(access(started,F_OK)!=0 && xrtTimer()<deadline)xrtSleep(10);
    CHECK(access(started,F_OK)==0);
    xevent* retired=xrtEventCreate(false,false);
    CHECK(retired!=NULL);
    xideLanguageCheckWakeOnRetirement(check,retired);
    xideLanguageCheckCancel(check);
    CHECK(xrtEventWaitFor(retired,XIDE_XRT_TIMEOUT_MS(3000))==XWAIT_OK);
    CHECK(xideLanguageCheckWorkerFinished(check));
    CHECK(xideLanguageCheckState(check,NULL,0)==XIDE_CHECK_CANCELLED && !xideLanguageCheckResult(check));
    xideLanguageCheckDestroy(check);
    xrtEventDestroy(retired);
}

int main(int argc,char** argv)
{
    CHECK(argc==3 && argv[1][0]=='/' && argv[2][0]=='/');
    char compiler[PATH_MAX],entry[PATH_MAX];
    path(compiler,argv[1],"xl");
    path(entry,argv[2],"入口😀.xl");
    verifyDecoding();
    xide_toolchains* tools=xideToolchainsCreate();
    CHECK(tools!=NULL);
    verifySaved(tools,compiler,argv[2],entry);
    verifyOverlay(tools,compiler,argv[2],entry);
    verifyCompletion(tools,compiler,argv[2],entry);
    verifyCancelledOverlay(tools,argv[2],entry);
    xideToolchainsDestroy(tools);
    printf("Linux language check passed %u checks over real saved and unsaved sources\n",checks);
    return 0;
}
