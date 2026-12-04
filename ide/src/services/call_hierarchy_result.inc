#include "services/call_hierarchy_result.h"
#include "platform/file_io.h"
#include "services/semantic_hierarchy.h"

#define CALL_SOURCE_BYTES (8u*1024u*1024u)

static int callPositionOrder(xide_lsp_position a,xide_lsp_position b)
{
 if(a.line!=b.line)return (a.line>b.line)-(a.line<b.line);
 return (a.character>b.character)-(a.character<b.character);
}

static int callRange(const xvalue* value,xide_lsp_position* start,xide_lsp_position* end)
{
 return position(field(value,"start"),start) && position(field(value,"end"),end) && callPositionOrder(*start,*end)<0;
}

static int callToken(const xvalue* item,int types,unsigned char digest[32],int* utf16Prefix)
{
 const xvalue* data=field(item,"data");
 const char* hash=string(field(data,"sha256"),64);
 const char* uri=string(field(data,"origin"),262144);
 int schema,prefix,start,end;
 size_t written=0;
 if(!uri || !hash || strlen(hash)!=64 || !xrtHexDecode(xrtStrView(hash),digest,32,&written,0) || written!=32 ||
    !integer(field(data,"schema"),&schema) || schema!=(types ? XIDE_HIERARCHY_TYPE : XIDE_HIERARCHY_CALL) ||
    !integer(field(data,"prefix"),&prefix) || (prefix!=0 && (prefix!=1 || !types)) ||
    !integer(field(data,"start"),&start) || !integer(field(data,"end"),&end) ||
    end<=start || (unsigned)end>CALL_SOURCE_BYTES)return 0;
 if(utf16Prefix)*utf16Prefix=prefix;
 return 1;
}

static void callRelease(void* data)
{
 xide_call_result* result=data;
 for(size_t i=0;i<result->count;++i){free(result->groups[i].path);free(result->groups[i].label);}
 xrtFree(result->groups);xideTextFileClear(&result->snapshot);xrtFree(result);
}

static int callGroup(xide_call_group* group,const xvalue* item,const xvalue* sites,int types,size_t* bytes)
{
 const char* name=string(field(item,"name"),512);
 const char* uri=string(field(item,"uri"),262144);
 xide_lsp_position start={0},end={0},selection={0},tail={0};
 unsigned char hash[32];
 int kind;
 if(!name || !xrtUtf8Valid(xrtStrView(name),NULL) || !uri || !integer(field(item,"kind"),&kind) ||
    (types ? (kind!=5 && kind!=10 && kind!=11 && kind!=23) : (kind!=6 && kind!=12)) ||
    !callToken(item,types,hash,NULL) || !callRange(field(item,"range"),&start,&end) ||
    !callRange(field(item,"selectionRange"),&selection,&tail) || callPositionOrder(start,selection)>0 || callPositionOrder(tail,end)>0)
  return 0;
 group->path=xideLspUriToPath(uri,NULL);
 if(!group->path || !xidePathHasExtension(group->path,".xl") || !charge(bytes,strlen(group->path)+1))return 0;
 const char* leaf=xidePathFilename(group->path);
 size_t length=strlen(name)+strlen(leaf)+80;
 if(!charge(bytes,length) || !(group->label=malloc(length)))return 0;
 if(sites)snprintf(group->label,length,"%s  ·  %s:%u  ·  %zu 处",name,leaf,(unsigned)selection.line+1,xrtValueCount(sites));
 else snprintf(group->label,length,"%s  ·  %s:%u",name,leaf,(unsigned)selection.line+1);
 group->item=item;group->sites=sites;
 return 1;
}

static int callSameFile(const xfileinfo* a,const xfileinfo* b)
{
 const uint32 required=XFILE_INFO_SIZE|XFILE_INFO_MODIFY_TIME|XFILE_INFO_IDENTITY;
 return a->Type==XFILE_TYPE_FILE && b->Type==XFILE_TYPE_FILE && (a->Available&required)==required &&
        a->Available==b->Available && a->Size==b->Size && a->Device==b->Device && a->Identity==b->Identity &&
        a->Modified==b->Modified && a->Attributes==b->Attributes &&
        (!(a->Available&XFILE_INFO_CHANGE_TIME) || a->Changed==b->Changed);
}

int xideCallDiskCurrent(const char* path,const xfileinfo* identity)
{
 xfileinfo info={0};
 return path && identity && xideIoReceiptStat(path,&info) && callSameFile(identity,&info);
}

static int callReadSource(const char* path,const unsigned char digest[32],xide_call_result* result,
 int (*stop)(void*),void* user)
{
 xfile file=xideIoOpen(path,XFILE_READ);
 if(!file)return 0;
 xfileinfo first={0},last={0};
 int okay=xideIoReceiptFileStat(file,&first) && callSameFile(&first,&first) && first.Size<=CALL_SOURCE_BYTES+3u;
 size_t size=okay ? (size_t)first.Size : 0;
 unsigned char* raw=okay ? xrtMalloc(size+1) : NULL;
 okay=raw!=NULL;
 for(size_t at=0;okay && at<size;){
  size_t want=size-at,got=0;if(want>65536)want=65536;
  okay=(!stop || !stop(user)) && xrtReadFull(file,raw+at,want,&got) && got==want;
  at+=got;
 }
 unsigned char probe=0,hash[32];
 size_t got=0,skip=okay && size>=3 && !memcmp(raw,"\xef\xbb\xbf",3) ? 3 : 0;
 okay=okay && (!stop || !stop(user)) && xrtRead(file,&probe,1,&got) && !got &&
      xideIoReceiptFileStat(file,&last) && callSameFile(&first,&last) &&
      xrtSha256(raw+skip,size-skip,hash) && !memcmp(hash,digest,32) &&
      xideTextFileDecode(raw,size,&result->snapshot,NULL) && xideCallDiskCurrent(path,&first);
 xrtClose(file);xrtFree(raw);
 if(okay)result->identity=first;
 return okay;
}

static int callVerify(xide_call_result* result,const xvalue* job,int types,int (*stop)(void*),void* user)
{
 unsigned char digest[32],hash[32];
 const xvalue* item=field(job,"item");
 const xvalue* text=field(job,"text");
 xstrview overlay={0};
 xide_lsp_position at[2]={{0}};
 int prefix;
 if(!callToken(item,types,digest,&prefix) || !callRange(field(job,"range"),at,at+1) || (stop && stop(user)))return 0;
 if(text){
  if(!xrtValueGetString(text,&overlay) || overlay.Size>CALL_SOURCE_BYTES+3u)return 0;
  size_t skip=types && overlay.Size>=3 && !memcmp(overlay.Data,"\xef\xbb\xbf",3) ? 3u : 0u;
  if(prefix!=(skip!=0) || overlay.Size-skip>CALL_SOURCE_BYTES ||
     !xrtSha256(overlay.Data+skip,overlay.Size-skip,hash) || memcmp(hash,digest,32))return 0;
 }else if(prefix || !callReadSource(result->groups[0].path,digest,result,stop,user))return 0;
 if((stop && stop(user)) || !xideLspPositionsToOffsets(text?overlay.Data:result->snapshot.text,at,2) ||
    at[1].offset<=at[0].offset)return 0;
 result->start=at[0];result->end=at[1];
 return 1;
}

void xideCallDecode(xide_reference_result* out,int kind,int (*stop)(void*),void* user)
{
 const xvalue* value=field(out->message,"result");
 int id;
 if(kind<XIDE_CALL_PREPARE || kind>XIDE_TYPE_JUMP)return;
 const int types=kind>=XIDE_TYPE_PREPARE;
 const int jump=kind==XIDE_CALL_JUMP || kind==XIDE_TYPE_JUMP;
 const int prepare=kind==XIDE_CALL_PREPARE || kind==XIDE_TYPE_PREPARE;
 const char* rpc=string(field(out->message,"jsonrpc"),16);
 if(!jump && (!rpc || strcmp(rpc,"2.0") || field(out->message,"method") ||
              !integer(field(out->message,"id"),&id) || !id || field(out->message,"error")))return;
 if(!jump && xrtValueType(value)==XVALUE_NULL){out->valid=1;return;}
 if(!jump && xrtValueType(value)!=XVALUE_ARRAY)return;
 size_t count=jump?1:xrtValueCount(value),bytes=count*sizeof(xide_call_group);
 if((prepare && count>1) || count>ROW_LIMIT || bytes>STORAGE_LIMIT)return;
 xide_call_result* result=xrtCalloc(1,sizeof(*result));
 if(!result)return;
 out->payload=result;out->releasePayload=callRelease;
 result->groups=count ? xrtCalloc(count,sizeof(*result->groups)) : NULL;
 if(count && !result->groups)return;
 for(size_t i=0;i<count;++i){
  if(stop && stop(user))return;
  const xvalue* row=xrtValueArrayGet(value,i);
  const int hasSites=!jump && !prepare && !types;
  const xvalue* item=jump?field(out->message,"item"):hasSites?field(row,kind==XIDE_CALL_INCOMING?"from":"to"):row;
  const xvalue* sites=hasSites ? field(row,"fromRanges") : NULL;
  size_t n=xrtValueCount(sites);
  if(hasSites && (xrtValueType(sites)!=XVALUE_ARRAY || !n || n>=ROW_LIMIT))return;
  xide_call_group* group=result->groups+i;result->count=i+1;
  if(!callGroup(group,item,sites,types,&bytes) || n+1>ROW_LIMIT-result->rows)return;
  group->first=result->rows;result->rows+=n+1;
  for(size_t j=0;j<n;++j){
   xide_lsp_position at[2]={{0}};
   if((stop && stop(user)) || !callRange(xrtValueArrayGet(sites,j),at,at+1))return;
  }
 }
 out->valid=jump ? callVerify(result,out->message,types,stop,user) : (!stop || !stop(user));
}

const xide_call_group* xideCallResultRow(const xide_call_result* result,size_t row,size_t* site)
{
 if(site)*site=SIZE_MAX;
 if(!result || !site || row>=result->rows)return NULL;
 size_t lo=0,hi=result->count;
 while(lo+1<hi){size_t mid=lo+(hi-lo)/2;if(result->groups[mid].first<=row)lo=mid;else hi=mid;}
 const xide_call_group* group=result->groups+lo;
 if(row>group->first)*site=row-group->first-1;
 return group;
}
