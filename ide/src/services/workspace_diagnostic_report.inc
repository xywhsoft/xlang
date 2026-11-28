/* Runs on the workspace coordinator, after source verification. */
#define WORKSPACE_DIAGNOSTIC_ID "workspace:"
typedef struct diagnostic_digest {xsha256 hash;size_t bytes;xcancel* cancel;} diagnostic_digest;

static bool digestDiagnosticBytes(xbytesview data,void* user)
{
 diagnostic_digest* digest=user;
 return !stopped(digest->cancel) && charge(&digest->bytes,data.Size,GUARD_BYTES) &&
        xrtSha256Update(&digest->hash,data.Data,data.Size);
}

static int captureDiagnosticGroups(xide_language_check* check,symbol_record* record,xcancel* cancel)
{
 xvalue* result=xideLanguageCheckResult(check);
 const xvalue* documents=field(result,"documents");
 record->diagnostics=xrtValueArray();
 int okay=record->diagnostics && xrtValueType(documents)==XVALUE_ARRAY &&
          xrtValueGetBool(field(result,"ok"),&record->diagnosticsComplete);
 for(size_t i=0;okay && i<xrtValueCount(documents);++i){
  const xvalue* document=xrtValueArrayGet(documents,i);
  const xvalue *path=field(document,"path"),*items=field(document,"diagnostics");
  const char* name=string(path);
  if(!name || xrtValueType(items)!=XVALUE_ARRAY){okay=0;break;}
  if(!xidePathHasExtension(name,".xl"))continue;
  diagnostic_digest digest={.cancel=cancel};
  xrtSha256Init(&digest.hash);
  unsigned char hash[32];
  xjsonwriteconfig config;xrtJsonWriteConfigInit(&config);config.MaxOutputBytes=XIDE_LSP_BODY_BYTES;
  okay=xrtSha256Update(&digest.hash,name,strlen(name)+1) &&
       xrtJsonWrite(items,&config,digestDiagnosticBytes,&digest) && xrtSha256Final(&digest.hash,hash);
  if(!okay)break;
  char id[sizeof(WORKSPACE_DIAGNOSTIC_ID)+64]=WORKSPACE_DIAGNOSTIC_ID;
  for(size_t j=0;j<sizeof(hash);++j)snprintf(id+sizeof(WORKSPACE_DIAGNOSTIC_ID)-1+2*j,3,"%02x",hash[j]);
  xvalue* row=xrtValueObject();
  okay=row && charge(&record->bytes,strlen(name)+sizeof(id)+digest.bytes+128,GUARD_BYTES) &&
       xrtValueObjectSet(row,view("path"),path) && xrtValueObjectSet(row,view("diagnostics"),items) &&
       xrtValueObjectSetNew(row,view("resultId"),xrtValueString(view(id))) &&
       xrtValueArrayAppend(record->diagnostics,row);
  xrtValueRelease(row);
 }
 xrtValueRelease(result);
 return okay;
}

static int diagnosticPathOrder(const void* left,const void* right)
{
 const symbol_root* const* a=left;
 const symbol_root* const* b=right;
 int order=xidePathNativeKeyCompare((*a)->key,(*b)->key);
 if(order)return order;
 return ((*a)->scopeIndex>(*b)->scopeIndex)-((*a)->scopeIndex<(*b)->scopeIndex);
}

static xbytesview uriKey(const char* text)
{return (xbytesview){(const unsigned char*)text,strlen(text)};}

static int appendDiagnosticReport(xvalue* items,const char* uri,int opened,int version,
                                  const xvalue* diagnostic,const char* previous)
{
 const xvalue* resultId=field(diagnostic,"resultId");
 const char* id=string(resultId);
 int unchanged=id && previous && !strcmp(id,previous);
 xvalue* row=xrtValueObject();
 int okay=row && xrtValueObjectSetNew(row,view("uri"),xrtValueString(view(uri))) &&
  xrtValueObjectSetNew(row,view("version"),opened?xrtValueInt(version):xrtValueNull()) &&
  xrtValueObjectSetNew(row,view("kind"),xrtValueString(view(unchanged?"unchanged":"full"))) &&
  (!id || xrtValueObjectSet(row,view("resultId"),resultId));
 if(okay && !unchanged)okay=diagnostic?
  xrtValueObjectSet(row,view("items"),field(diagnostic,"diagnostics")):
  xrtValueObjectSetNew(row,view("items"),xrtValueArray());
 if(okay)okay=xrtValueArrayAppend(items,row);
 xrtValueRelease(row);
 return okay;
}

static int previousDiagnosticReports(const xvalue* known,xmap* previous,xcancel* cancel,symbol_output* out)
{
 size_t count=xrtValueCount(known);
 if(!xrtMapInit(previous,sizeof(const char*)))return fail(out,"Cannot allocate workspace diagnostic result IDs.");
 if(xrtValueType(known)!=XVALUE_ARRAY || count>ROOT_LIMIT)goto invalid;
 for(size_t i=0;i<count;++i){
  if(stopped(cancel))return 0;
  const xvalue* row=xrtValueArrayGet(known,i);
  const char* uri=string(field(row,"uri")),*id=string(field(row,"value"));
  char* file=label(uri)?xideLspUriToPath(uri,NULL):NULL;
  int valid=file && id && xrtValueType(field(row,"value"))==XVALUE_STRING;
  free(file);
  if(!valid || xrtMapHas(previous,uriKey(uri)))goto invalid;
  if(!xrtMapSet(previous,uriKey(uri),&id))return fail(out,"Cannot index workspace diagnostic result IDs.");
 }
 return 1;
invalid:
 out->code=-32602;
 return fail(out,"Invalid workspace diagnostic previousResultIds.");
}

static int workspaceDiagnosticReport(symbol_input* in,const xarray* roots,xmap* previous,xcancel* cancel,symbol_output* out)
{
 xarray ordered={0};xmap emitted={0};
 const xvalue* known=in->selection;
 size_t count=xrtValueCount(known);
 xvalue* items=xrtValueArray();
 int okay=items && xrtArrayInit(&ordered,sizeof(symbol_root*)) && xrtMapInit(&emitted,1);
 symbol_root* all=(symbol_root*)roots->Data;
 for(size_t i=0;okay && i<roots->Count;++i){
  if(stopped(cancel))goto done;
  symbol_root* root=all+i;
  if(!root->duplicate)okay=root->diagnostic && xrtArrayPush(&ordered,&root);
 }
 if(!okay || !xrtArraySort(&ordered,diagnosticPathOrder))goto failed;
 symbol_root** sorted=(symbol_root**)ordered.Data;
 for(size_t first=0;first<ordered.Count;){
  if(stopped(cancel))goto done;
  size_t last=first+1;
  symbol_root* chosen=sorted[first];
  const xls_context* owner=NULL;
  xideAnalysisCatalogFindNative(in->diagnosticCatalog,chosen->key,&owner);
  while(last<ordered.Count && !xidePathNativeKeyCompare(sorted[first]->key,sorted[last]->key)){
   if(owner==in->contexts[sorted[last]->scopeIndex])chosen=sorted[last];
   ++last;
  }
  int opened=findName(in->names,chosen->key);
  char* owned=opened<0?xideLspPathToUri(chosen->path,NULL):NULL;
  const char* uri=opened<0?owned:in->docs[opened].key;
  int version=opened<0?0:(int)((int64)in->docs[opened].revision+INT_MIN);
  const char* const* id=uri?xrtMapGet(previous,uriKey(uri)):NULL;
  unsigned char yes=1;
  okay=uri && appendDiagnosticReport(items,uri,opened>=0,version,chosen->diagnostic,id?*id:NULL) &&
   (!id || xrtMapSet(&emitted,uriKey(uri),&yes));
  free(owned);
  if(!okay)goto failed;
  first=last;
 }
 /* Withdraw removed workspace reports without clearing independent document
    reports, whose result IDs are issued in a separate namespace. */
 for(size_t i=0;i<count;++i){
  if(stopped(cancel))goto done;
  const xvalue* row=xrtValueArrayGet(known,i);
  const char* uri=string(field(row,"uri")),*id=string(field(row,"value"));
  if(!strncmp(id,WORKSPACE_DIAGNOSTIC_ID,sizeof(WORKSPACE_DIAGNOSTIC_ID)-1) &&
     !xrtMapHas(&emitted,uriKey(uri)) && !appendDiagnosticReport(items,uri,0,0,NULL,NULL))goto failed;
 }
 out->wire=xrtValueObject();
 if(!out->wire || !xrtValueObjectSet(out->wire,view("items"),items))goto failed;
 goto done;
failed:
 fail(out,"Cannot encode the complete workspace diagnostic report.");
done:
 xrtValueRelease(items);xrtArrayUnit(&ordered);xrtMapUnit(&emitted);
 return out->wire && !*out->error && !stopped(cancel);
}
