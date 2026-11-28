/* Only advertise direct edits to clients that can enforce document versions. */
static int acceptsCodeActionEdits(const xvalue* capabilities)
{
 const xvalue* edits=get(get(capabilities,"workspace"),"workspaceEdit");
 const xvalue* client=get(get(capabilities,"textDocument"),"codeAction");
 bool versioned=false;
 return xrtValueGetBool(get(edits,"documentChanges"),&versioned) && versioned &&
  xrtValueType(get(get(get(client,"codeActionLiteralSupport"),"codeActionKind"),"valueSet"))==XVALUE_ARRAY;
}

static int codeActionCapability(xvalue* capabilities)
{
 xvalue *provider=xrtValueObject(),*kinds=xrtValueArray(),*kind=xrtValueString(sv("quickfix"));
 int okay=provider && kinds && kind && xrtValueArrayAppend(kinds,kind) &&
          xrtValueObjectSet(provider,sv("codeActionKinds"),kinds) &&
          put(provider,"resolveProvider",xrtValueBool(false)) &&
          xrtValueObjectSet(capabilities,sv("codeActionProvider"),provider);
 xrtValueRelease(kind);xrtValueRelease(kinds);xrtValueRelease(provider);
 return okay;
}

/* 1 requests quickfix, 0 filters it out, -1 rejects malformed parameters. */
static int quickFixRequested(const xvalue* context)
{
 const xvalue *only=get(context,"only"),*trigger=get(context,"triggerKind");
 int kind=0;
 if(xrtValueType(get(context,"diagnostics"))!=XVALUE_ARRAY ||
    (trigger && (!integer(trigger,&kind) || (kind!=1 && kind!=2))))return -1;
 if(!only)return 1;
 if(xrtValueType(only)!=XVALUE_ARRAY)return -1;
 int accepted=0;
 for(size_t i=0;i<xrtValueCount(only);++i){
  xstrview value={0};
  if(!xrtValueGetString(xrtValueArrayGet(only,i),&value) || memchr(value.Data,0,value.Size))return -1;
  if(value.Size==8 && !memcmp(value.Data,"quickfix",8))accepted=1;
 }
 return accepted;
}

static xvalue* codeActionResult(const xls_quick_fix* fix,const document* doc)
{
 if(!fix)return NULL;
 xvalue* actions=xrtValueArray();
 if(!actions || !fix->title)return actions;
 xvalue *action=xrtValueObject(),*edit=xrtValueObject(),*changes=xrtValueArray(),
        *documentEdit=xrtValueObject(),*target=xrtValueObject(),*edits=xrtValueArray(),
        *replacement=xrtValueObject(),*range=xrtValueObject();
 int okay=action && edit && changes && documentEdit && target && edits && replacement && range &&
    put(range,"start",positionValue(fix->start)) && put(range,"end",positionValue(fix->end)) &&
    xrtValueObjectSet(replacement,sv("range"),range) &&
    put(replacement,"newText",xrtValueString(sv(fix->replacement))) &&
    xrtValueArrayAppend(edits,replacement) &&
    put(target,"uri",xrtValueString(sv(doc->uri))) && put(target,"version",xrtValueInt(doc->version)) &&
    xrtValueObjectSet(documentEdit,sv("textDocument"),target) &&
    xrtValueObjectSet(documentEdit,sv("edits"),edits) &&
    xrtValueArrayAppend(changes,documentEdit) &&
    xrtValueObjectSet(edit,sv("documentChanges"),changes) &&
    put(action,"title",xrtValueString(sv(fix->title))) &&
    put(action,"kind",xrtValueString(sv("quickfix"))) &&
    xrtValueObjectSet(action,sv("edit"),edit) && xrtValueArrayAppend(actions,action);
 xrtValueRelease(action);xrtValueRelease(edit);xrtValueRelease(changes);xrtValueRelease(documentEdit);
 xrtValueRelease(target);xrtValueRelease(edits);xrtValueRelease(replacement);xrtValueRelease(range);
 if(!okay){xrtValueRelease(actions);return NULL;}
 return actions;
}
