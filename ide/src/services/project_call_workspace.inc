static int callInputsCurrent(reference_input* in,reference_output* out,xcancel* cancel)
{
 xide_model_error error={0};
 for(size_t i=0;i<out->prepareDependencies.Count;++i){
  if(stopped(cancel))return 0;
  if(!xlsDependencyCaptureValidate(((xls_dependency_capture**)out->prepareDependencies.Data)[i])){
   out->code=-32801;
   return fail(out,"Call hierarchy compilation routing changed.");
  }
 }
 for(size_t i=0;i<out->guards.Count;++i){
  if(stopped(cancel))return 0;
  if(!xideLanguageInputGuardValidate(((xide_language_input_guard**)out->guards.Data)[i],stopped,cancel,&error)){
   out->code=-32801;
   return fail(out,"Call hierarchy source or resolution inputs changed.");
  }
 }
 return referenceScopeCurrent(in,out,cancel);
}

static int callWorkspaceScopes(reference_input* in,reference_output* out,xcancel* cancel)
{
 call_collection calls={0};
 int okay=xrtArrayInit(&calls.rows,sizeof(call_row)) &&
          xrtArrayInit(&calls.endpoints,sizeof(call_endpoint*)) &&
          xrtArrayInit(&out->guards,sizeof(xide_language_input_guard*));
 if(!okay)fail(out,"Cannot allocate bounded workspace call collection.");
 out->stats.workspaceScopes=xideRenameScopeCount(in->renameScope);
 for(size_t i=0;okay && i<out->stats.workspaceScopes;++i){
  if(stopped(cancel)){okay=0;break;}
  reference_input child=*in;
  child.scope=(xls_context*)xideRenameScopeAt(in->renameScope,i);
  child.workspacePart=1;
  child.paths=(path_index){0};
  child.calls=&calls;
  xtaskvalue result={0};
  xtaskoutcome state=execute(cancel,&child,&result);
  pathIndexUnit(&child.paths);
  reference_output* part=result.Value;
  okay=state==XTASK_SUCCESS && part && !*part->error;
  if(okay){
   workspaceStats(&out->stats,&part->stats);
   okay=workspaceGuards(out,part);
  }else if(!stopped(cancel)){
   out->code=part?part->code:0;
   fail(out,part && *part->error ? part->error : "A workspace call scope did not complete.");
  }
  if(result.Destroy)result.Destroy(result.Value,result.DestroyData);
  if(okay)++out->stats.workspaceCompleted;
 }
 if(okay)okay=callResults(in,&calls,cancel,out);
 callCollectionUnit(&calls);
 if(okay)XIDE_REFERENCE_WORKSPACE_FENCE(SIZE_MAX);
 return okay;
}

static xtaskoutcome executeCallWorkspace(xcancel* cancel,void* data,xtaskvalue* value)
{
 reference_input* in=data;
 reference_output* out=xrtCalloc(1,sizeof(*out));
 if(!out)return XTASK_FAILED;
 out->stats.thread=xrtThreadCurrentId();
 if(!referenceScopeCurrent(in,out,cancel))goto done;
 if(in->callMode==CALL_PREPARE){
  xtaskoutcome state=execute(cancel,in,value);
  if(state!=XTASK_SUCCESS){freeOutput(out,NULL);return state;}
  reference_output* prepared=value->Value;
  prepared->stats.scopeValidations+=out->stats.scopeValidations;
  freeOutput(out,NULL);
  *value=(xtaskvalue){0};
  out=prepared;
 }else if(!callWorkspaceScopes(in,out,cancel))goto done;
 int current=0;
 if(!*out->error && out->guards.Count){
  if(out->frame)current=referenceFrameCurrent(in,out,cancel);
  else if(out->locations)current=in->requestId ? referenceFrame(in,out,cancel) : callInputsCurrent(in,out,cancel);
 }
 if(current){
  out->stats.workspaceGuardBytes=out->guardBytes+out->guards.Capacity*sizeof(xide_language_input_guard*);
  if(in->requestId)clearOutputFacts(out);
  *value=(xtaskvalue){out,freeOutput,NULL};
  return XTASK_SUCCESS;
 }
done:
 if(stopped(cancel)){freeOutput(out,NULL);return XTASK_CANCELLED;}
 if(!*out->error)fail(out,"Call hierarchy analysis did not complete.");
 free(out->frame);out->frame=NULL;out->frameBytes=0;
 clearOutputFacts(out);
 *value=(xtaskvalue){out,freeOutput,NULL};
 return XTASK_SUCCESS;
}
