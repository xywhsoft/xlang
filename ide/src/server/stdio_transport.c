#if defined(__linux__) && !defined(_GNU_SOURCE)
#define _GNU_SOURCE
#endif
#include "server/stdio_transport.h"
#include <stdlib.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <unistd.h>
#endif

enum { chunkSize=16384 };
struct xls_stdio_reader {
 xide_lsp_owned_message_proc receive;
 xls_stdio_end_proc end;
 void* user;
 xatomic32 stop;
#ifdef _WIN32
 HANDLE thread;
#else
 xthread* thread;
 int cancel[2];
#endif
};

/* Return bytes, zero on EOF/stop, or -1 on an I/O error. */
static int readChunk(xls_stdio_reader* reader,char* bytes)
{
#ifdef _WIN32
 (void)reader;
 DWORD count=0;
 if(ReadFile(GetStdHandle(STD_INPUT_HANDLE),bytes,chunkSize,&count,NULL))return (int)count;
 DWORD error=GetLastError();
 return error==ERROR_BROKEN_PIPE || error==ERROR_HANDLE_EOF || error==ERROR_NO_DATA ? 0 : -1;
#else
 struct pollfd ready[2]={{.fd=reader->cancel[0],.events=POLLIN},{.fd=STDIN_FILENO,.events=POLLIN}};
 for(;;) {
  if(poll(ready,2,-1)<0) {
   if(errno==EINTR)continue;
   return -1;
  }
  if(ready[0].revents & (POLLIN|POLLHUP))return 0;
  if((ready[0].revents & (POLLERR|POLLNVAL)) ||
     (ready[1].revents & (POLLERR|POLLNVAL)))return -1;
  ssize_t count=read(STDIN_FILENO,bytes,chunkSize);
  if(count<0 && errno==EINTR)continue;
  return (int)count;
 }
#endif
}

static void readFrames(xls_stdio_reader* reader)
{
 xide_lsp_stream stream={0};
 xide_model_error error={0};
 const char* failure=NULL;
 char bytes[chunkSize];
 int count=0;
 while(!xrtAtomic32Load(&reader->stop,XMEMORY_ACQUIRE) && (count=readChunk(reader,bytes))>0) {
  if(!xideLspStreamFeedOwned(&stream,bytes,(size_t)count,reader->receive,reader->user,&error)) {
   failure=error.message;
   break;
  }
 }
 if(!failure && !xrtAtomic32Load(&reader->stop,XMEMORY_ACQUIRE)) {
  if(count<0)failure="Cannot read LSP stdin.";
  else if(!xideLspStreamEnd(&stream,&error))failure=error.message;
 }
 xideLspStreamClear(&stream);
 reader->end(reader->user,failure);
}

#ifdef _WIN32
static DWORD WINAPI inputThread(void* user) { readFrames(user); return 0; }
#else
static int32 inputThread(void* user) { readFrames(user); return 0; }

static int cancellationPipe(int ends[2])
{
#ifdef __linux__
 if(pipe2(ends,O_CLOEXEC)<0)return 0;
#else
 if(pipe(ends)<0)return 0;
 if(fcntl(ends[0],F_SETFD,FD_CLOEXEC)<0 || fcntl(ends[1],F_SETFD,FD_CLOEXEC)<0)goto failed;
#endif
 /* A closed inherited descriptor must stay closed for protocol I/O. */
 for(int i=0;i<2;++i) {
  if(ends[i]>STDERR_FILENO)continue;
  int replacement=fcntl(ends[i],F_DUPFD_CLOEXEC,STDERR_FILENO+1);
  if(replacement<0)goto failed;
  close(ends[i]);
  ends[i]=replacement;
 }
 return 1;
failed:
 close(ends[0]);
 close(ends[1]);
 return 0;
}
#endif

xls_stdio_reader* xlsStdioReaderStart(xide_lsp_owned_message_proc receive,
                                     xls_stdio_end_proc end,void* user)
{
 if(!receive || !end)return NULL;
 xls_stdio_reader* reader=calloc(1,sizeof(*reader));
 if(!reader)return NULL;
 reader->receive=receive;
 reader->end=end;
 reader->user=user;
 xrtAtomic32Init(&reader->stop,0);
#ifdef _WIN32
 reader->thread=CreateThread(NULL,0,inputThread,reader,0,NULL);
#else
 if(cancellationPipe(reader->cancel)) {
  reader->thread=xrtThreadCreate(inputThread,reader,0);
  if(!reader->thread) {
   close(reader->cancel[0]);
   close(reader->cancel[1]);
  }
 }
#endif
 if(reader->thread)return reader;
 free(reader);
 return NULL;
}

void xlsStdioReaderStop(xls_stdio_reader* reader)
{
 if(!reader)return;
 xrtAtomic32Store(&reader->stop,1,XMEMORY_RELEASE);
#ifdef _WIN32
 /* A read can begin after CancelSynchronousIo observes no pending I/O. */
 do { CancelSynchronousIo(reader->thread); } while(WaitForSingleObject(reader->thread,20)==WAIT_TIMEOUT);
 CloseHandle(reader->thread);
#else
 /* Hangup is persistent across both an active poll and one that starts late. */
 close(reader->cancel[1]);
 xrtThreadWait(reader->thread);
 xrtThreadDestroy(reader->thread);
 close(reader->cancel[0]);
#endif
 free(reader);
}

int xlsStdioWrite(const char* bytes,size_t length)
{
 if(!bytes || !length)return 0;
#ifdef _WIN32
 HANDLE output=GetStdHandle(STD_OUTPUT_HANDLE);
#endif
 while(length) {
  size_t count=length>chunkSize ? chunkSize : length;
#ifdef _WIN32
  DWORD done=0;
  if(!WriteFile(output,bytes,(DWORD)count,&done,NULL) || !done)return 0;
#else
  ssize_t done=write(STDOUT_FILENO,bytes,count);
  if(done<0 && errno==EINTR)continue;
  if(done<=0)return 0;
#endif
  bytes+=done;
  length-=done;
 }
 return 1;
}
