/* Included by language_check.c under XLS_COMPILER_XRT. Results borrow only
 * while the guard is held. Reuse the IDE's existing definition proof. */
#include "services/language_imports.h"
#include "analysis/import_sites.h"

static xvalue* importPosition(xls_position pos)
{
 xvalue* value=xrtValueObject();
 if(value && put(value,"line",xrtValueInt(pos.line)) && put(value,"character",xrtValueInt(pos.character)))return value;
 xrtValueRelease(value);return NULL;
}
static xvalue* importRange(xls_position start,xls_position end)
{
 xvalue* value=xrtValueObject();
 if(value && put(value,"start",importPosition(start)) && put(value,"end",importPosition(end)))return value;
 xrtValueRelease(value);return NULL;
}
static xvalue* importLocation(xide_language_check* q,const char* target,
 xls_position start,xls_position end,int point,int proof)
{
 char* uri=xideLspPathToUri(target,NULL);
 xvalue* item=xrtValueObject();
 int okay=uri && item && put(item,point ? "uri" : "target",xrtValueString(sv(uri))) &&
  put(item,"range",importRange(start,end)) && (!point || !proof || put(item,"xlang",definitionProof(q,uri)));
 free(uri);
 if(!okay){xrtValueRelease(item);return NULL;}
 return item;
}
xvalue* xideLanguageCheckImports(xide_language_check* q,const char* path,int version,
 const xls_position* cursor,int proof,int* failed,int* waiting)
{
 *failed=*waiting=0;
 if(!q || !path)return NULL;
 xvalue* result=NULL;
 xideCheckLock(&q->lock);
 if(q->state!=XIDE_CHECK_READY || q->guardState!=XIDE_GUARD_RUNNING || cancelled(q) || !q->retainedSnapshots)goto done;
 /* A rejected entry has no typed locations. Only this exact entry can
  * answer a miss. An open dependency may still need its own entry check. */
 bool accepted=true;
 int rejectedEntry=!q->tokenCheck && q->nativeSemantic && q->semanticTarget &&
  xidePathLexicalEqual(path,q->path) && xrtValueGetBool(get(q->result,"ok"),&accepted) && !accepted;
 if(!q->tokenCheck && !q->errorImports && !rejectedEntry)goto done;
 const xls_module_graph* graph=q->tokenCheck ? xlsSemanticCheckModules(q->tokenCheck) : q->errorImports;
 size_t count=xlsModuleGraphImportCount(graph);
 if(cursor && !count && !rejectedEntry)goto done;
 const xls_text* text=NULL;
 for(size_t i=0;i<q->snapshotCount;++i){
  if(q->snapshots[i].version==version && xidePathLexicalEqual(path,q->snapshots[i].path)){
   text=q->snapshotTexts[i];break;
  }
 }
 if(!text)goto done;
 const xvalue* row=reportedPath(q->guardFiles,path);
 const char* importer=string(get(row,"path"));int64 kind=0;
 if(!importer || !xrtValueGetInt(get(row,"kind"),&kind) || !(kind&1))goto done;
 size_t offset=0,bom=xlsTextSize(text)>=3 && !memcmp(xlsTextData(text),"\xef\xbb\xbf",3) ? 3 : 0;
 if(cursor && (!xlsTextOffset(text,*cursor,&offset) || offset<bom)){
  if(rejectedEntry && !(result=xrtValueNull()))goto error;
  goto done;
 }
 if(q->headerState){
  if(!xidePathLexicalEqual(path,q->path))goto done;
  if(q->headerState==XIDE_HEADER_IDLE){
   q->headerState=XIDE_HEADER_QUEUED;
   if(!wakeNavigation(q))q->headerState=XIDE_HEADER_FAILED;
  }
  if(q->headerState==XIDE_HEADER_FAILED)goto error;
  if(q->headerState!=XIDE_HEADER_DONE){*waiting=1;goto done;}
 }
 if(!cursor && !(result=xrtValueArray()))goto error;
 for(size_t i=0;i<count;++i){
  xls_import_site site;
  if(!xlsModuleGraphImportAt(graph,i,&site) || strcmp(site.importer,importer))continue;
  if(cursor){
   if(offset-bom<site.start || offset-bom>=site.end)continue;
   result=importLocation(q,site.target,(xls_position){0},(xls_position){0},1,proof);
   if(!result)goto error;
   break;
  }
  xls_position start,end;
  if(!xlsTextPosition(text,bom+site.start,&start) || !xlsTextPosition(text,bom+site.end,&end))goto error;
  xvalue* link=importLocation(q,site.target,start,end,0,0);
  if(!link || !xrtValueArrayAppendNew(result,link))goto error;
 }
 if(cursor && rejectedEntry && !result && !(result=xrtValueNull()))goto error;
 goto done;
error:
 xrtValueRelease(result);result=NULL;*failed=1;
done:
 xideCheckUnlock(&q->lock);return result;
}
