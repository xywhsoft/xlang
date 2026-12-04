/* Collect only the selected adjacency. Copy an endpoint once per distinct
 * neighbor of a provider; no graph or AST needs to remain pinned by a reply. */
typedef struct call_endpoint {xide_call_item item;xide_path_key* key;} call_endpoint;
typedef struct call_row {call_endpoint* endpoint;xide_call_range site;} call_row;
struct call_collection {xarray endpoints,rows;size_t bytes;int found;};

static int referenceCursorPosition(const reference_input*,const reference_record*,reference_output*);

static void callCollectionUnit(call_collection* calls)
{
 for(size_t i=0;i<calls->endpoints.Count;++i){
  call_endpoint* item=((call_endpoint**)calls->endpoints.Data)[i];
  free(item->key);xrtFree(item);
 }
 xrtArrayUnit(&calls->endpoints);
 xrtArrayUnit(&calls->rows);
}

static int callStorageFits(const call_collection* calls)
{
 size_t bytes=calls->bytes;
 return calls->rows.Capacity<=RESULT_BYTES/sizeof(call_row) &&
        calls->endpoints.Capacity<=RESULT_BYTES/sizeof(call_endpoint*) &&
        charge(&bytes,calls->rows.Capacity*sizeof(call_row),RESULT_BYTES) &&
        charge(&bytes,calls->endpoints.Capacity*sizeof(call_endpoint*),RESULT_BYTES);
}

static call_endpoint* addCallEndpoint(call_collection* calls,const xide_call_item* item)
{
 size_t pathBytes=strlen(item->path)+1;
 xide_path_key* key=xidePathNativeKey(item->path);
 if(!key)return NULL;
 size_t bytes=sizeof(call_endpoint);
 if(!charge(&bytes,pathBytes,RESULT_BYTES) ||
    !charge(&bytes,item->name.Size,RESULT_BYTES) ||
    !charge(&calls->bytes,bytes,RESULT_BYTES) ||
    !charge(&calls->bytes,xidePathKeyBytes(key),RESULT_BYTES)){free(key);return NULL;}
 call_endpoint* endpoint=xrtMalloc(bytes);
 if(!endpoint){free(key);return NULL;}
 char* path=(char*)(endpoint+1);
 memcpy(path,item->path,pathBytes);
 memcpy(path+pathBytes,item->name.Data,item->name.Size);
 *endpoint=(call_endpoint){*item,key};
 endpoint->item.path=path;
 endpoint->item.name.Data=path+pathBytes;
 if(!xrtArrayPush(&calls->endpoints,&endpoint)){free(key);xrtFree(endpoint);return NULL;}
 return callStorageFits(calls) ? endpoint : NULL;
}

static int callMatch(const reference_input* in,const xide_call_graph* graph,const xide_reference_key* key,
 size_t* item,reference_output* out)
{
 enum xide_reference_match match=in->callPath ? xideSemanticCallGraphFindIdentity(graph,in->callPath,&in->callIdentity,item) :
                                               xideSemanticCallGraphFind(graph,key,item);
 if(match==XIDE_REFERENCE_MATCH)return 1;
 if(match==XIDE_REFERENCE_SOURCE_CHANGED)out->code=-32801;
 return fail(out,match==XIDE_REFERENCE_SOURCE_CHANGED ? "Call hierarchy declaration source changed." : "Invalid native call hierarchy declaration.");
}

static int appendCallRows(reference_input* in,const reference_record* record,const xide_reference_key* key,xcancel* cancel,reference_output* out)
{
 size_t item;
 if(!callMatch(in,record->calls,key,&item,out))return 0;
 if(item==SIZE_MAX)return 1;
 call_collection* calls=in->calls;
 calls->found=1;
 int incoming=in->callMode==CALL_INCOMING;
 xide_call_view view;
 if(!xideSemanticCallGraphCalls(record->calls,item,incoming,&view))return fail(out,"Cannot read checked call adjacency.");
 size_t previous=SIZE_MAX;
 call_endpoint* endpoint=NULL;
 for(size_t i=0;i<view.count;++i){
  if(stopped(cancel))return 0;
  xide_call_site site;
  if(!xideSemanticCallGraphCallAt(&view,i,&site))return fail(out,"Invalid checked call site.");
  size_t other=incoming ? site.from : site.to;
  if(other!=previous){
   xide_call_item peer;
   if(!xideSemanticCallGraphItem(record->calls,other,&peer) || !(endpoint=addCallEndpoint(calls,&peer)))
    return fail(out,"Cannot retain bounded call hierarchy endpoint.");
   previous=other;
  }
  call_row row={endpoint,site.range};
  if(calls->rows.Count>=RESULT_BYTES/sizeof(row) || !xrtArrayPush(&calls->rows,&row) || !callStorageFits(calls))
   return fail(out,"Call hierarchy result storage exceeded.");
 }
 return 1;
}

static int appendTypeRows(reference_input* in,const reference_record* record,xcancel* cancel,reference_output* out)
{
 size_t item;
 enum xide_reference_match match=xideSemanticTypeGraphFind(record->types,in->callPath,&in->callIdentity,&item);
 if(match!=XIDE_REFERENCE_MATCH){
  if(match==XIDE_REFERENCE_SOURCE_CHANGED)out->code=-32801;
  return fail(out,"Type hierarchy declaration source changed or its identity is invalid.");
 }
 if(item==SIZE_MAX)return 1;
 call_collection* items=in->calls;
 items->found=1;
 xide_type_view view;
 if(!xideSemanticTypeGraphNeighbors(record->types,item,in->callMode==CALL_INCOMING,&view))
  return fail(out,"Cannot read checked type adjacency.");
 for(size_t i=0;i<view.count;++i){
  if(stopped(cancel))return 0;
  size_t peer;unsigned relation;xide_type_item type;
  if(!xideSemanticTypeGraphNeighborAt(&view,i,&peer,&relation) || !xideSemanticTypeGraphItem(record->types,peer,&type))
   return fail(out,"Invalid checked type hierarchy item.");
  call_row row={.endpoint=addCallEndpoint(items,&type)};
  if(!row.endpoint || items->rows.Count>=RESULT_BYTES/sizeof(row) || !xrtArrayPush(&items->rows,&row) ||
     !callStorageFits(items))return fail(out,"Type hierarchy result storage exceeded.");
 }
 return 1;
}

static int callPositionOrder(xide_lsp_position a,xide_lsp_position b)
{
 if(a.line!=b.line)return (a.line>b.line)-(a.line<b.line);
 return (a.character>b.character)-(a.character<b.character);
}

static int callRangeOrder(xide_call_range a,xide_call_range b)
{
 int order=callPositionOrder(a.start,b.start);
 return order ? order : callPositionOrder(a.end,b.end);
}

static int callEndpointOrder(const call_endpoint* a,const call_endpoint* b)
{
 int order=xidePathNativeKeyCompare(a->key,b->key);
 return order ? order : callRangeOrder(a->item.selection,b->item.selection);
}

static int callRowOrder(const void* a,const void* b)
{
 const call_row *left=a,*right=b;
 int order=callEndpointOrder(left->endpoint,right->endpoint);
 return order ? order : callRangeOrder(left->site,right->site);
}

static xvalue* callWireRange(xide_call_range range)
{
 xvalue* value=xrtValueObject();
 if(value && put(value,"start",wirePosition(range.start)) && put(value,"end",wirePosition(range.end)))return value;
 xrtValueRelease(value);
 return NULL;
}

static xvalue* callUri(const char* path)
{
 char* uri=xideLspPathToUri(path,NULL);
 xvalue* value=uri ? xrtValueString(sv(uri)) : NULL;
 free(uri);
 return value;
}

static xvalue* callWireData(const xide_hierarchy_identity* identity,xvalue* origin,enum xide_hierarchy_kind schema)
{
 char hex[65];
 size_t size=0;
 if(!xrtHexEncode(identity->sha256,sizeof(identity->sha256),hex,sizeof(hex),&size,0) || size!=64)return NULL;
 xvalue* data=xrtValueObject();
 if(data && put(data,"schema",xrtValueInt(schema)) && put(data,"origin",xrtValueRetain(origin)) &&
    put(data,"sha256",xrtValueString((xstrview){hex,size})) && put(data,"start",xrtValueInt(identity->start)) &&
    put(data,"end",xrtValueInt(identity->end)) && put(data,"prefix",xrtValueInt(identity->utf16Prefix)))return data;
 xrtValueRelease(data);
 return NULL;
}

static xvalue* callWireItem(const xide_hierarchy_item* item,xvalue* origin,enum xide_hierarchy_kind schema)
{
 xvalue* value=xrtValueObject();
 int okay=value && put(value,"name",xrtValueString(item->name)) &&
          put(value,"kind",xrtValueInt(item->kind)) && put(value,"uri",callUri(item->path)) &&
          put(value,"range",callWireRange(item->range)) && put(value,"selectionRange",callWireRange(item->selection)) &&
          (!origin || put(value,"data",callWireData(&item->identity,origin,schema)));
 if(okay)return value;
 xrtValueRelease(value);
 return NULL;
}

static int prepareCallItem(reference_input* in,reference_output* out,reference_record* record,xide_reference_key* key)
{
 if(!referenceCursorPosition(in,record,out))return 0;
 size_t item=SIZE_MAX;
 if(key && !callMatch(in,record->calls,key,&item,out))return 0;
 out->locations=xrtValueArray();
 if(!out->locations)return fail(out,"Cannot allocate call hierarchy preparation.");
 if(item!=SIZE_MAX){
  xide_call_item callable;
  if(!xideSemanticCallGraphItem(record->calls,item,&callable))return fail(out,"Invalid checked call hierarchy item.");
  xvalue* origin=in->requestId ? callUri(in->path) : NULL;
  xvalue* value=!in->requestId || origin ? callWireItem(&callable,origin,XIDE_HIERARCHY_CALL) : NULL;
  xrtValueRelease(origin);
  if(!value || !xrtValueArrayAppendNew(out->locations,value))return fail(out,"Cannot encode checked call hierarchy item.");
  if(!in->requestId)out->callKey=xideSemanticReferenceKeyRetain(key);
 }
 return 1;
}

static int prepareTypeItem(reference_input* in,reference_output* out,const reference_job* job)
{
 if(!job->typePositionValid){
  out->code=-32602;
  return fail(out,"Type hierarchy cursor is not a valid UTF16 position in the checked source.");
 }
 if(job->typeItem==SIZE_MAX){
  out->locations=xrtValueNull();
  return out->locations ? 1 : fail(out,"Cannot encode empty type hierarchy preparation.");
 }
 xide_type_item type;
 if(!xideSemanticTypeGraphItem(job->record->types,job->typeItem,&type))
  return fail(out,"Invalid checked type hierarchy item.");
 xvalue* origin=callUri(in->path);
 xvalue* item=origin ? callWireItem(&type,origin,XIDE_HIERARCHY_TYPE) : NULL;
 xrtValueRelease(origin);
 out->locations=xrtValueArray();
 if(item && out->locations){
  if(xrtValueArrayAppendNew(out->locations,item))return 1;
 }else xrtValueRelease(item);
 return fail(out,"Cannot encode type hierarchy preparation.");
}

static int callItemsAgree(const xide_call_item* a,const xide_call_item* b)
{
 return a->kind==b->kind && !callRangeOrder(a->range,b->range) &&
        a->identity.utf16Prefix==b->identity.utf16Prefix &&
        a->identity.start==b->identity.start && a->identity.end==b->identity.end &&
        !memcmp(a->identity.sha256,b->identity.sha256,sizeof(a->identity.sha256)) &&
        a->name.Size==b->name.Size && !memcmp(a->name.Data,b->name.Data,a->name.Size);
}

static size_t callGroupEnd(const call_row* rows,size_t first,size_t count,xcancel* cancel)
{
 const call_endpoint* peer=rows[first].endpoint;
 size_t end=first+1;
 while(end<count && !callEndpointOrder(peer,rows[end].endpoint)){
  if(stopped(cancel) || (peer!=rows[end].endpoint && !callItemsAgree(&peer->item,&rows[end].endpoint->item)))return 0;
  ++end;
 }
 return end;
}

static int callWriteInt(xjsonwriter* writer,const char* name,int64_t value)
{
 return xrtJsonWriterName(writer,sv(name)) && xrtJsonWriterInt(writer,value);
}

static int callWriteString(xjsonwriter* writer,const char* name,xstrview value)
{
 return xrtJsonWriterName(writer,sv(name)) && xrtJsonWriterString(writer,value);
}

static int callWritePosition(xjsonwriter* writer,const char* name,xide_lsp_position position)
{
 return xrtJsonWriterName(writer,sv(name)) && xrtJsonWriterObject(writer) &&
        callWriteInt(writer,"line",position.line) && callWriteInt(writer,"character",position.character) &&
        xrtJsonWriterEnd(writer);
}

static int callWriteRange(xjsonwriter* writer,xide_call_range range)
{
 return xrtJsonWriterObject(writer) && callWritePosition(writer,"start",range.start) &&
        callWritePosition(writer,"end",range.end) && xrtJsonWriterEnd(writer);
}

static int callWriteItem(xjsonwriter* writer,const xide_hierarchy_item* item,xstrview uri,xstrview origin,enum xide_hierarchy_kind schema)
{
 const xide_call_identity* identity=&item->identity;
 char hex[65];
 size_t size=0;
 return xrtHexEncode(identity->sha256,sizeof(identity->sha256),hex,sizeof(hex),&size,0) && size==64 &&
        xrtJsonWriterObject(writer) &&
        callWriteString(writer,"name",item->name) && callWriteInt(writer,"kind",item->kind) &&
        callWriteString(writer,"uri",uri) &&
        xrtJsonWriterName(writer,sv("range")) && callWriteRange(writer,item->range) &&
        xrtJsonWriterName(writer,sv("selectionRange")) && callWriteRange(writer,item->selection) &&
        xrtJsonWriterName(writer,sv("data")) && xrtJsonWriterObject(writer) &&
        callWriteInt(writer,"schema",schema) && callWriteString(writer,"origin",origin) &&
        callWriteString(writer,"sha256",(xstrview){hex,size}) &&
        callWriteInt(writer,"start",identity->start) && callWriteInt(writer,"end",identity->end) &&
        callWriteInt(writer,"prefix",identity->utf16Prefix) &&
        xrtJsonWriterEnd(writer) && xrtJsonWriterEnd(writer);
}

/* Large protocol replies are built once as bounded JSON bytes on this worker.
 * The request still needs every workspace input proof after framing. */
static int callFrame(reference_input* in,const call_row* rows,size_t count,xcancel* cancel,reference_output* out)
{
 xjsonwriteconfig config;
 xrtJsonWriteConfigInit(&config);
 config.MaxOutputBytes=XIDE_LSP_BODY_BYTES;
 xjsonwriter* writer=xrtJsonWriterCreate(&config);
 char* origin=xideLspPathToUri(in->path,NULL);
 const char* direction=in->callMode==CALL_INCOMING ? "from" : "to";
 int okay=writer && origin && xrtJsonWriterObject(writer) &&
          callWriteString(writer,"jsonrpc",sv("2.0")) &&
          xrtJsonWriterName(writer,sv("id")) && xrtJsonWriterValue(writer,in->requestId) &&
          xrtJsonWriterName(writer,sv("result")) && xrtJsonWriterArray(writer);
 size_t groups=0;
 char* uri=NULL;
 const char* lastPath=NULL;
 for(size_t first=0;okay && first<count;){
  if(stopped(cancel)){okay=0;break;}
  size_t end=callGroupEnd(rows,first,count,cancel);
  if(!end){
   fail(out,"Cannot merge compatible, complete call hierarchy results.");
   okay=0;
   break;
  }
  const xide_call_item* item=&rows[first].endpoint->item;
  if(!lastPath || strcmp(lastPath,item->path)){
   free(uri);
   uri=xideLspPathToUri(item->path,NULL);
   lastPath=item->path;
  }
  if(in->typeHierarchy)okay=uri && callWriteItem(writer,item,sv(uri),sv(origin),XIDE_HIERARCHY_TYPE);
  else{
   okay=uri && xrtJsonWriterObject(writer) && xrtJsonWriterName(writer,sv(direction)) &&
        callWriteItem(writer,item,sv(uri),sv(origin),XIDE_HIERARCHY_CALL) &&
        xrtJsonWriterName(writer,sv("fromRanges")) && xrtJsonWriterArray(writer);
   for(size_t i=first;okay && i<end;++i){
    if(stopped(cancel)){okay=0;break;}
    if(i==first || callRangeOrder(rows[i-1].site,rows[i].site))okay=callWriteRange(writer,rows[i].site);
   }
   okay=okay && xrtJsonWriterEnd(writer) && xrtJsonWriterEnd(writer);
  }
  ++groups;
  first=end;
 }
 free(uri);
 free(origin);
 size_t size=0;
 char* json=NULL;
 if(okay && !stopped(cancel) && xrtJsonWriterEnd(writer) && xrtJsonWriterEnd(writer) && xrtJsonWriterFinish(writer))
  json=xrtJsonWriterTake(writer,&size);
 if(json)out->frame=xideLspFrameJson((xstrview){json,size},&out->frameBytes,NULL);
 xrtFree(json);
 if(writer)xrtJsonWriterFree(writer);
 if(!out->frame){
  if(stopped(cancel) || *out->error)return 0;
  out->code=-32603;
  return fail(out,"Cannot encode bounded call hierarchy response.");
 }
 out->stats.encodedFrameBytes=out->frameBytes;
 out->stats.locations=groups;
 return 1;
}

static int callResults(reference_input* in,call_collection* calls,xcancel* cancel,reference_output* out)
{
 if(!calls->found){out->code=-32801;return fail(out,"Hierarchy item is no longer present in the workspace.");}
 if(!xrtArraySort(&calls->rows,callRowOrder))return fail(out,"Cannot sort bounded call hierarchy results.");
 const call_row* rows=(const call_row*)calls->rows.Data;
 if(in->requestId)return callFrame(in,rows,calls->rows.Count,cancel,out);
 out->locations=xrtValueArray();
 if(!out->locations)return fail(out,"Cannot allocate bounded call hierarchy results.");
 int incoming=in->callMode==CALL_INCOMING;
 for(size_t i=0;i<calls->rows.Count;){
  if(stopped(cancel))return 0;
  size_t end=callGroupEnd(rows,i,calls->rows.Count,cancel);
  if(!end)return fail(out,"Cannot merge compatible, complete call hierarchy results.");
  const call_endpoint* peer=rows[i].endpoint;
  xvalue *entry=xrtValueObject(),*ranges=xrtValueArray();
  int okay=entry && ranges && put(entry,incoming?"from":"to",callWireItem(&peer->item,NULL,XIDE_HIERARCHY_CALL));
  for(size_t j=i;okay && j<end;++j){
   if(stopped(cancel)){okay=0;break;}
   if(j!=i && !callRangeOrder(rows[j-1].site,rows[j].site))continue;
   xvalue* range=callWireRange(rows[j].site);
   okay=range && xrtValueArrayAppendNew(ranges,range);
  }
  if(okay){okay=put(entry,"fromRanges",ranges);ranges=NULL;}
  if(okay){okay=xrtValueArrayAppendNew(out->locations,entry);entry=NULL;}
  xrtValueRelease(entry);xrtValueRelease(ranges);
  if(!okay)return fail(out,"Cannot merge compatible, complete call hierarchy results.");
  i=end;
 }
 out->stats.locations=xrtValueCount(out->locations);
 xjsonwriteconfig config;
 xrtJsonWriteConfigInit(&config);config.MaxOutputBytes=RESULT_WIRE_BYTES;
 size_t bytes=0;
 return xrtJsonWrite(out->locations,&config,countWire,&bytes) ? 1 : fail(out,"Call hierarchy response exceeded its wire budget.");
}
