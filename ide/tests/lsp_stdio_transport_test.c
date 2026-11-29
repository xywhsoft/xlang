#include "server/stdio_transport.h"
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
typedef HANDLE pipe_end;
static int makePipe(pipe_end ends[2]) { return CreatePipe(ends,ends+1,NULL,0)!=0; }
static void closeEnd(pipe_end end) { CloseHandle(end); }
static int putBytes(pipe_end end,const char* bytes,size_t length)
{ DWORD done=0;return WriteFile(end,bytes,(DWORD)length,&done,NULL) && done==length; }
static int getBytes(pipe_end end,char* bytes,size_t length)
{ DWORD done=0;return ReadFile(end,bytes,(DWORD)length,&done,NULL) && done==length; }
static int redirect(int output,pipe_end end,pipe_end* old)
{
 DWORD target=output ? STD_OUTPUT_HANDLE : STD_INPUT_HANDLE;
 *old=GetStdHandle(target);
 return SetStdHandle(target,end)!=0;
}
static int restore(int output,pipe_end old)
{ return SetStdHandle(output ? STD_OUTPUT_HANDLE : STD_INPUT_HANDLE,old)!=0; }
#else
#include <signal.h>
#include <unistd.h>
typedef int pipe_end;
static int makePipe(pipe_end ends[2]) { return pipe(ends)==0; }
static void closeEnd(pipe_end end) { close(end); }
static int putBytes(pipe_end end,const char* bytes,size_t length)
{ return write(end,bytes,length)==(ssize_t)length; }
static int getBytes(pipe_end end,char* bytes,size_t length)
{ return read(end,bytes,length)==(ssize_t)length; }
static int redirect(int output,pipe_end end,pipe_end* old)
{
 int target=output ? STDOUT_FILENO : STDIN_FILENO;
 *old=dup(target);
 if(*old<0)return 0;
 if(dup2(end,target)>=0)return 1;
 close(*old);
 return 0;
}
static int restore(int output,pipe_end old)
{
 int okay=dup2(old,output ? STDOUT_FILENO : STDIN_FILENO)>=0;
 close(old);
 return okay;
}
#endif

#define CHECK(expr) do { if(!(expr)) { \
 fprintf(stderr,"lsp_stdio_transport_test:%d: %s\n",__LINE__,#expr); return 0; \
} } while(0)

typedef struct capture {
 xevent received,finished;
 unsigned messages,ends;
 int reject;
 char error[160];
} capture;

static const char body[]=" {\"id\":\"中😀\"} ";

static int receive(xvalue* object,size_t length,void* user)
{
 capture* c=user;
 xstrview text={0};
 if(length!=sizeof(body)-1 ||
    !xrtValueGetString(xrtValueObjectGet(object,XRT_STR_LITERAL("id")),&text) ||
    !xrtStrEqual(text,XRT_STR_LITERAL("中😀")))return 0;
 ++c->messages;
 if(c->reject)return 0;
 xrtValueRelease(object);
 xrtEventSet(&c->received);
 return 1;
}

static void finish(void* user,const char* error)
{
 capture* c=user;
 ++c->ends;
 if(error)snprintf(c->error,sizeof(c->error),"%s",error);
 xrtEventSet(&c->finished);
}

enum finish_mode { END_CLEAN, END_PARTIAL, END_REJECT, STOP_OPEN, STOP_IDLE };

static int checkInput(enum finish_mode mode)
{
 char frame[128];
 int length=snprintf(frame,sizeof(frame),"Content-Length: %zu\r\n\r\n%s",sizeof(body)-1,body);
 pipe_end ends[2],old;
 capture c={.reject=mode==END_REJECT};
 CHECK(length>5 && (size_t)length<sizeof(frame));
 CHECK(xrtEventInit(&c.received,0,0) && xrtEventInit(&c.finished,0,0));
 CHECK(makePipe(ends) && redirect(0,ends[0],&old));
 xls_stdio_reader* reader=xlsStdioReaderStart(receive,finish,&c);
 CHECK(reader);
 if(mode!=STOP_IDLE) {
  CHECK(putBytes(ends[1],frame,5));
  size_t remaining=(size_t)length-5;
  CHECK(putBytes(ends[1],frame+5,mode==END_PARTIAL ? remaining-1 : remaining));
 }
 if(mode==END_CLEAN || mode==STOP_OPEN)
  CHECK(xrtEventWaitFor(&c.received,5000)==XWAIT_OK);
 if(mode==END_CLEAN || mode==END_PARTIAL)closeEnd(ends[1]);
 if(mode<=END_REJECT)CHECK(xrtEventWaitFor(&c.finished,5000)==XWAIT_OK);
 xlsStdioReaderStop(reader);
 CHECK(restore(0,old));
 if(mode>=STOP_OPEN) {
  char byte=0;
  CHECK(putBytes(ends[1],"!",1) && getBytes(ends[0],&byte,1) && byte=='!');
 }
 if(mode>=END_REJECT)closeEnd(ends[1]);
 closeEnd(ends[0]);
 CHECK(c.ends==1 && c.messages==(unsigned)(mode==END_CLEAN || mode==END_REJECT || mode==STOP_OPEN));
 if(mode==END_PARTIAL)CHECK(strstr(c.error,"partial"));
 else if(mode==END_REJECT)CHECK(strstr(c.error,"rejected"));
 else CHECK(!*c.error);
 CHECK(xrtEventUnit(&c.received) && xrtEventUnit(&c.finished));
 return 1;
}

static int checkOutput(void)
{
 pipe_end ends[2],old;
 const char expected[]={'a',0,'\r','\n','\xff'};
 char received[sizeof(expected)];
 CHECK(makePipe(ends) && redirect(1,ends[1],&old));
 CHECK(!xlsStdioWrite(NULL,0) && xlsStdioWrite(expected,sizeof(expected)));
 CHECK(getBytes(ends[0],received,sizeof(received)) && !memcmp(expected,received,sizeof(expected)));
 closeEnd(ends[0]);
 CHECK(!xlsStdioWrite(expected,sizeof(expected)));
 CHECK(restore(1,old));
 closeEnd(ends[1]);
 return 1;
}

#ifndef _WIN32
static int checkClosedDescriptors(void)
{
 capture c={0};
 CHECK(xrtEventInit(&c.finished,0,0));
 int input=dup(STDIN_FILENO),output=dup(STDOUT_FILENO);
 CHECK(input>=0 && output>=0);
 CHECK(close(STDIN_FILENO)==0 && close(STDOUT_FILENO)==0);
 xls_stdio_reader* reader=xlsStdioReaderStart(receive,finish,&c);
 CHECK(reader);
 int writeRejected=!xlsStdioWrite("!",1);
 xwaitresult finished=xrtEventWaitFor(&c.finished,3000);
 xlsStdioReaderStop(reader);
 CHECK(restore(0,input) && restore(1,output));
 CHECK(writeRejected && finished==XWAIT_OK && c.ends==1 && !c.messages && strstr(c.error,"Cannot read"));
 CHECK(xrtEventUnit(&c.finished));
 return 1;
}
#endif

int main(void)
{
#ifndef _WIN32
 if(signal(SIGPIPE,SIG_IGN)==SIG_ERR)return 1;
 if(!checkClosedDescriptors())return 1;
#endif
 if(!checkInput(END_CLEAN) || !checkInput(END_PARTIAL) || !checkInput(END_REJECT))return 1;
 for(int i=0;i<32;++i) {
  if(!checkInput(STOP_OPEN) || !checkInput(STOP_IDLE))return 1;
 }
 if(!checkOutput())return 1;
 puts("lsp_stdio_transport_test passed: frame ownership, EOF, 64 reader cancellations and raw stdout.");
 return 0;
}
