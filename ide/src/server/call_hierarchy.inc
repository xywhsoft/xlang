enum call_method {PREPARE_CALLS,INCOMING_CALLS,OUTGOING_CALLS};

static bool callPosition(const xvalue* value,int* line,int* column)
{
 return integer(get(value,"line"),line) && integer(get(value,"character"),column) && *line>=0 && *column>=0;
}

static bool readHierarchyIdentity(const xvalue* data,enum xide_hierarchy_kind domain,xide_hierarchy_identity* identity)
{
 int schema,start,end,prefix;
 size_t bytes=0;
 const char* hash=string(get(data,"sha256"));
 if(!integer(get(data,"schema"),&schema) || schema!=(int)domain || !integer(get(data,"start"),&start) || start<0 ||
    !integer(get(data,"end"),&end) || end<=start || !integer(get(data,"prefix"),&prefix) || (prefix!=0 && prefix!=1) ||
    !hash || strlen(hash)!=64 || !xrtHexDecode(sv(hash),identity->sha256,sizeof(identity->sha256),&bytes,0) ||
    bytes!=sizeof(identity->sha256))return false;
 identity->start=(uint32_t)start;identity->end=(uint32_t)end;identity->utf16Prefix=prefix;
 return true;
}

static int callDocument(server* s,const char* uri,const char* path)
{
 int index=find(s,uri);
 if(index>=0)return index;
 for(size_t i=0;i<DOC_LIMIT;++i)
  if(s->docs[i].uri && xidePathLexicalEqual(s->docs[i].path,path))return (int)i;
 return -1;
}

static void requestHierarchy(server* s,const xvalue* id,const xvalue* params,enum call_method method,
 enum xide_hierarchy_kind domain)
{
 if(s->cliCompletion || s->cliDiagnostics){response(s,id,NULL,-32601,"Hierarchy requests require native analysis.");return;}
 if(s->renameWorkspaceDirty){response(s,id,NULL,-32803,"Hierarchy is waiting for current workspace configuration.");return;}
 bool prepare=method==PREPARE_CALLS;
 const xvalue* item=get(params,"item");
 const xvalue* data=get(item,"data");
 const char* uri=prepare ? string(get(get(params,"textDocument"),"uri")) : string(get(data,"origin"));
 const char* itemUri=prepare ? NULL : string(get(item,"uri"));
 char* origin=uri ? xideLspUriToPath(uri,NULL) : NULL;
 char* target=itemUri ? xideLspUriToPath(itemUri,NULL) : NULL;
 int line=0,column=0;
 xide_hierarchy_identity identity={0};
 bool okay=xideLspRequestIdValid(id) && origin && xidePathHasExtension(origin,".xl") &&
           (prepare ? callPosition(get(params,"position"),&line,&column) :
                      target && xidePathHasExtension(target,".xl") && readHierarchyIdentity(data,domain,&identity));
 int entry=okay ? callDocument(s,uri,origin) : -1;
 if(!okay || (prepare && entry>=0 && !validPosition(s->docs+entry,line,column))){
  response(s,id,NULL,-32602,prepare ? "Hierarchy requires a valid xlang URI and UTF16 position." :
                                     "Hierarchy requires a valid item returned by this service.");
  goto done;
 }
 size_t slot;
 if(!referenceSlot(s,id,&slot))goto done;
 int binding;
 xls_context* context=referenceContext(s,origin,entry,&binding);
 if(s->catalog && binding<0){
  xlsContextRelease(context);
  response(s,id,NULL,-32602,"Hierarchy requires an unambiguous configured source owner.");
  goto done;
 }
 xls_analysis_document docs[DOC_LIMIT];
 size_t count=referenceDocuments(s,docs);
 if(!s->references)s->references=xideProjectReferencesCreate(s->cache,s->compiler,s->modules);
 xvalue* captured=xrtValueDeepClone(id);
 xide_reference_query* query=NULL;
 const char* trigger=entry>=0?s->docs[entry].uri:NULL;
 if(context && captured){
  if(prepare){
   query=(domain==XIDE_HIERARCHY_TYPE ? xideProjectTypesPrepareFramed : xideProjectCallsPrepareFramed)
    (s->references,s->catalog,context,docs,count,trigger,origin,line,column,captured);
  }else{
   query=(domain==XIDE_HIERARCHY_TYPE ? xideProjectTypesExpandFramed : xideProjectCallsExpandFramed)
    (s->references,s->catalog,context,docs,count,trigger,origin,target,&identity,method==INCOMING_CALLS,captured);
  }
 }
 xlsContextRelease(context);
 if(!scheduleReference(s,slot,entry,captured,query))response(s,id,NULL,-32603,"Cannot start background hierarchy analysis.");
done:
 free(origin);free(target);
}
