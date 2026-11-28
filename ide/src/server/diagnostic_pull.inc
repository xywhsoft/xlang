/* Standard pulls borrow the same immutable, actor-verified publications as
   push diagnostics. The protocol owner only tracks document and report IDs. */
#define DIAGNOSTIC_IDENTIFIER "xlang"

static void diagnosticSchedule(server*,int,unsigned);

static int diagnosticPullCapability(xvalue* capabilities,int workspace)
{
 xvalue* provider=xrtValueObject();
 if(provider && put(provider,"identifier",xrtValueString(sv(DIAGNOSTIC_IDENTIFIER))) &&
    put(provider,"interFileDependencies",xrtValueBool(true)) &&
    put(provider,"workspaceDiagnostics",xrtValueBool(workspace!=0)))
  return put(capabilities,"diagnosticProvider",provider);
 xrtValueRelease(provider);
 return 0;
}

static void finishDiagnosticPull(server* s,diagnostic_pull_request* request,xvalue* result,int code,const char* reason)
{
 if(code || result)response(s,request->id,result,code,reason);
 xrtValueRelease(request->id);
 *request=(diagnostic_pull_request){0};
}

static void cancelDiagnosticPull(server* s,const xvalue* id,int code,const char* reason)
{
 if(!s->pullDiagnostics)return;
 for(size_t i=0;i<DOC_LIMIT;++i){
  diagnostic_pull_request* request=s->diagnosticPull+i;
  if(request->id && (!id || sameId(request->id,id)))finishDiagnosticPull(s,request,NULL,code,reason);
 }
}

static int diagnosticPullSettled(server* s,int index)
{
 return !s->diagnosticReset && !s->diagnosticNeedsSnapshot && !s->diagnosticPathCount && !s->diagnosticQuery &&
        !s->diagnosticDue[index] && !s->diagnosticFailed[index] &&
        !(s->diagnosticResult && s->diagnosticResultRoot==index) &&
        !(s->check && s->checkForDiagnostics && s->checkDocument==index);
}
static const xvalue* diagnosticPullGroup(server* s,int index)
{
 if(!diagnosticPullSettled(s,index) || !s->pullRevision[index])return NULL;
 document* d=s->docs+index;
 const xvalue* group=xideDiagnosticPublicationGroup(s->diagnosticPublication,s->pullGroupIndex[index]);
 int version=0;
 return group && integer(get(group,"version"),&version) && version==d->version ? group : NULL;
}

static void requestDiagnosticPull(server* s,const xvalue* id,const xvalue* params)
{
 if(!s->pullDiagnostics){response(s,id,NULL,-32601,"Diagnostic pulls were not negotiated.");return;}
 const xvalue* provider=get(params,"identifier"),*previous=get(params,"previousResultId");
 const char* identifier=string(provider),*namedId=string(id);
 xstrview old={0};
 int index=find(s,string(get(get(params,"textDocument"),"uri")));
 if(index<0 || (s->catalog && s->docs[index].binding<0) ||
    (provider && (!identifier || strcmp(identifier,DIAGNOSTIC_IDENTIFIER))) ||
    (previous && (xrtValueType(previous)!=XVALUE_STRING || !xrtValueGetString(previous,&old))) ||
    (namedId && strlen(namedId)>65535)){
  response(s,id,NULL,-32602,"Diagnostic pull requires an open xlang document, valid provider and string previousResultId.");return;
 }
 size_t slot=DOC_LIMIT;
 for(size_t i=0;i<DOC_LIMIT;++i){
  if(s->diagnosticPull[i].id && sameId(s->diagnosticPull[i].id,id)){
   finishDiagnosticPull(s,&s->diagnosticPull[i],NULL,-32600,"Request ID is already active.");return;
  }
  if(!s->diagnosticPull[i].id && slot==DOC_LIMIT)slot=i;
 }
 if(slot==DOC_LIMIT){response(s,id,NULL,-32001,"The diagnostic pull queue is full.");return;}
 diagnostic_pull_request request={.id=xrtValueDeepClone(id),.document=index,.version=s->docs[index].version,
  .identity=s->docs[index].identity,.generation=s->generation};
 if(!request.id){response(s,id,NULL,-32603,"Unable to retain diagnostic request.");return;}
 if(old.Size && old.Size<sizeof(request.previous) && !memchr(old.Data,0,old.Size))
  memcpy(request.previous,old.Data,old.Size);
 s->diagnosticPull[slot]=request;
 if(s->diagnosticFailed[index])diagnosticSchedule(s,index,0);
}

/* Bypass debounce for requested entries. In-flight checks and puts already
   own the work, as indicated by their cleared due times. */
static int diagnosticPullPriority(server* s)
{
 if(!s->pullDiagnostics)return -1;
 int chosen=-1;
 for(size_t i=0;i<DOC_LIMIT;++i){
  const diagnostic_pull_request* request=s->diagnosticPull+i;
  int index=request->document;
  if(request->id && request->generation==s->generation && s->docs[index].uri &&
     s->docs[index].identity==request->identity && s->diagnosticDue[index] &&
     (chosen<0 || s->diagnosticOrder[index]<s->diagnosticOrder[chosen]))chosen=index;
 }
 return chosen;
}

static int diagnosticPullPublication(server* s,const xide_diagnostic_publication* next,const size_t* before,const size_t* after)
{
 for(size_t i=0;i<DOC_LIMIT;++i){
  s->pullGroupIndex[i]=after[i];
  if(after[i]==SIZE_MAX){s->pullRevision[i]=0;continue;}
  if(!s->pullRevision[i] || before[i]==SIZE_MAX ||
     !xideDiagnosticPublicationEqual(s->diagnosticPublication,before[i],next,after[i])){
   if(s->pullClock==ULLONG_MAX)return 0;
   s->pullRevision[i]=++s->pullClock;
  }
 }
 return 1;
}

static void diagnosticWorkspaceChanged(server* s)
{
 if(s->pullWorkspaceObserved && s->pullRefreshSupported)s->pullWorkspaceRefreshAt=GetTickCount64()+75;
}

static void diagnosticPullRefresh(server* s)
{
 if(!s->pullRefreshSupported)return;
 uint64_t now=GetTickCount64();
 if(s->pullRefreshId[0] && now<s->pullRefreshDeadline)return;
 s->pullRefreshId[0]=0;
 int wanted=0;
#ifdef XLS_COMPILER_XRT
 if(s->pullWorkspaceRefreshAt && now>=s->pullWorkspaceRefreshAt && !s->renameWorkspaceDirty){
  s->pullWorkspaceRefreshAt=0;
  wanted=1;
 }
#endif
 for(int i=0;i<DOC_LIMIT;++i)if(s->docs[i].uri && s->pullAnswered[i] &&
    s->pullAnswered[i]!=s->pullRevision[i] && s->pullNotified[i]!=s->pullRevision[i] && diagnosticPullGroup(s,i)){
  s->pullNotified[i]=s->pullRevision[i];
  wanted=1;
 }
 if(!wanted)return;
 if(s->pullRefreshClock==ULLONG_MAX){s->pullRefreshSupported=0;return;}
 snprintf(s->pullRefreshId,sizeof(s->pullRefreshId),"xlang-diagnostic-refresh:%llu",++s->pullRefreshClock);
 xvalue* message=xrtValueObject();
 if(message && put(message,"jsonrpc",xrtValueString(sv("2.0"))) &&
    put(message,"id",xrtValueString(sv(s->pullRefreshId))) &&
    put(message,"method",xrtValueString(sv("workspace/diagnostic/refresh")))){
  s->pullRefreshDeadline=now+10000;
  sendMessage(s,message);
 }else {xrtValueRelease(message);s->writeFailed=1;}
}

static int diagnosticPullResponse(server* s,const xvalue* message,const xvalue* id)
{
 const char* name=string(id);
 if(!s->pullRefreshId[0] || !name || strcmp(name,s->pullRefreshId))return 0;
 s->pullRefreshId[0]=0;
 if(get(message,"error"))s->pullRefreshSupported=0;
 return 1;
}

static void diagnosticPullPoll(server* s)
{
 if(!s->pullDiagnostics || s->shutdown || s->analysisLeaseToken)return;
 for(size_t i=0;i<DOC_LIMIT;++i){
  diagnostic_pull_request* request=s->diagnosticPull+i;
  if(!request->id)continue;
  int index=request->document;
  document* d=s->docs+index;
  if(!d->uri || d->identity!=request->identity || d->version!=request->version || s->generation!=request->generation){
   finishDiagnosticPull(s,request,NULL,-32801,"Diagnostic request inputs changed.");continue;
  }
  if(s->diagnosticFailed[index]){
   finishDiagnosticPull(s,request,NULL,-32603,"Unable to obtain verified diagnostics.");continue;
  }
  const xvalue* group=diagnosticPullGroup(s,index);
  if(!group){
   /* A navigation check can finish for a project entry which did not read
      the requested member. Run the explicit member check in that case. */
   if(diagnosticPullSettled(s,index)){
    if(request->retried)finishDiagnosticPull(s,request,NULL,-32603,"No verified diagnostic group was produced for the document.");
    else {request->retried=1;diagnosticSchedule(s,index,0);}
   }
   continue;
  }
  char resultId[32];
  snprintf(resultId,sizeof(resultId),"%llu",s->pullRevision[index]);
  int unchanged=!strcmp(request->previous,resultId);
  xvalue* result=xrtValueObject();
  if(!result || !put(result,"kind",xrtValueString(sv(unchanged?"unchanged":"full"))) ||
     !put(result,"resultId",xrtValueString(sv(resultId))) ||
     (!unchanged && !xrtValueObjectSet(result,sv("items"),get(group,"diagnostics")))){
   xrtValueRelease(result);finishDiagnosticPull(s,request,NULL,-32603,"Unable to encode diagnostic report.");continue;
  }
  s->pullAnswered[index]=s->pullRevision[index];
  finishDiagnosticPull(s,request,result,0,NULL);
 }
 diagnosticPullRefresh(s);
}
