/* Checked typed IR only. The native builder copies integer operand text
 * verbatim. For a builtin signed arithmetic operand already in its exact
 * execution domain, the value does not select a conversion, call, default
 * argument, layout or control-flow table. Verify *all* other typed input
 * bytes and always run the full native verifier on independent new nodes.
 * Any unsupported edit, cancellation or allocation failure declines. */
enum { XLS_IR_EDIT_LIMIT=128, XLS_IR_PROJECT_LIMIT=8192 };
typedef struct xls_ir_replacement { size_t at; char text[24]; } xls_ir_replacement;
typedef struct xls_ir_overlay {
    const XL6_IrModule* module;
    size_t first,at,end,next;
    XL6_AstNode* nodes;
    XL6_AstNode** edges;
    xarray* edits;
    size_t count;
} xls_ir_overlay;
static int xlsIrExpressionEdit(xarray* edits,size_t at,const char* text)
{
    xls_ir_replacement row={.at=at};
    size_t length=text ? strlen(text) : 0;
    if(!length || length>=sizeof(row.text))return 0;
    memcpy(row.text,text,length+1);
    for(size_t i=0;i<edits->Count;++i){
        xls_ir_replacement* old=xrtArrayGet(edits,i);
        if(old->at==at){*old=row;return 1;}
    }
    return edits->Count<XLS_IR_EDIT_LIMIT && xrtArrayPush(edits,&row);
}
/* Avoid preparing a persistent snapshot on ordinary structural edits.
 * This bounded pass can only reject work. It never authorizes reuse. */
static int xlsIrExpressionScan(const XL6_IrModule* m,const XL6_AstNode* n,XL6_IrNodeId id,
    size_t depth,size_t* left,int* changed)
{
    if(!n)return !id;
    if(!*left || depth>512 || ((*left&63u)==0 && xlsFrontendCancelPoll()))return 0;
    --*left;
    const XL6_IrNode* old=xl6IrNodeGet(m,id);
    if(!old || n->kind!=old->sourceKind || n->childCount!=old->childCount ||
       (n->childCount && (!n->children || !m->children || old->firstChild>m->childCount ||
        n->childCount>m->childCount-old->firstChild)))return 0;
    if(n->kind==XL6_AST_BINARY && xl6IrOpcodeFromAst(n)!=old->opcode)return 0;
    if(n->kind==XL6_AST_INT && n->text && old->text && strcmp(n->text,old->text)){
        const XL6_IrNode* op=xl6IrNodeGet(m,old->parent);
        if(!op || op->kind!=XL6_IR_NODE_BINARY)return 0;
        *changed=1;
    }
    for(size_t i=0;i<n->childCount;++i)
        if(!xlsIrExpressionScan(m,n->children[i],m->children[old->firstChild+i],depth+1,left,changed))return 0;
    return 1;
}
static int xlsIrExpressionCandidate(const xls_ir_result* previous,const XL6_AstNode* root,const xls_typed_module* input)
{
    const XL6_IrModule* m=&previous->module;
    const XL6_IrNode* top=xl6IrNodeGet(m,m->root);
    if(!previous->memo || !top || !root->children || !m->children || top->childCount!=root->childCount ||
       top->firstChild>m->childCount || top->childCount>m->childCount-top->firstChild)return 0;
    int changed=0;size_t left=XLS_IR_PROJECT_LIMIT*2;
    for(size_t i=0;i<root->childCount;++i){
        if((i&63u)==0 && xlsFrontendCancelPoll())return 0;
        xls_ir_input_proof* const* p=xrtArrayConstGet(&previous->memo->inputs,i);
        if(p && *p && (*p)->functionOwner){
            size_t slot;
            if(xlsTypedModuleFunctionIdentity(input,i,&slot)==(*p)->functionOwner && slot==(*p)->functionSlot)continue;
        }
        if(!xlsIrExpressionScan(m,root->children[i],m->children[top->firstChild+i],0,&left,&changed))return 0;
    }
    return changed;
}
/* Build a temporary structural tree with the old literal spellings. Type
 * trees and all other payloads are borrowed for the synchronous key call.
 * No mutation of the published module or the current frontend input. */
static int xlsIrExpressionProject(xls_ir_overlay* p,const XL6_AstNode* n,size_t depth,XL6_AstNode** out)
{
    if(!n){*out=NULL;return 1;}
    if(depth>512 || p->at>=p->end || n->childCount>(p->end-p->first)*4-p->next ||
       (n->childCount && !n->children) || xlsFrontendCancelPoint(XLS_CANCEL_IR_NODE,0))return 0;
    size_t at=p->at++;
    const XL6_IrNode* prior=p->module->nodes+at;
    if(n->kind!=prior->sourceKind)return 0;
    XL6_AstNode* copy=p->nodes+(at-p->first);*copy=*n;*out=copy;
    if(n->kind==XL6_AST_INT && n->text && prior->text && strcmp(n->text,prior->text)){
        const XL6_IrNode* op=xl6IrNodeGet(p->module,prior->parent);
        const XL6_IrType* t=xl6IrTypeGet(&p->module->types,prior->type);
        uint64_t before,after;
        if(!op || op->sourceKind!=XL6_AST_BINARY || op->kind!=XL6_IR_NODE_BINARY ||
           (op->opcode!=XL6_IR_OPCODE_ADD && op->opcode!=XL6_IR_OPCODE_SUB && op->opcode!=XL6_IR_OPCODE_MUL) ||
           !t || t->kind!=XL6_IR_TYPE_BUILTIN || t->cAbi!=XL6_IR_C_ABI_I64 ||
           op->operatorExecutionType!=prior->storageType || prior->type!=prior->storageType ||
           op->childCount!=2 || op->firstChild>p->module->childCount ||
           p->module->childCount-op->firstChild<2 || !p->module->children ||
           op->operatorOperandAbis[p->module->children[op->firstChild]==at+1 ? 0 : 1]!=XL6_IR_OPERATOR_OPERAND_EXACT ||
           n->literalData || n->literalDecoded || n->childCount || prior->literalData ||
           !xl6TypeParseIntegerMagnitude(n->text,&after) || !xl6TypeParseIntegerMagnitude(prior->text,&before) ||
           before>INT64_MAX || after>INT64_MAX ||
           !xlsIrExpressionEdit(p->edits,at,n->text))return 0;
        copy->text=prior->text;++p->count;
    }
    if(n->childCount){
        copy->children=p->edges+p->next;p->next+=n->childCount;
        for(size_t i=0;i<n->childCount;++i)
            if(!xlsIrExpressionProject(p,n->children[i],depth+1,&copy->children[i]))return 0;
    }
    return 1;
}
static int xlsIrExpressionSlot(const XL6_IrModule* module,const XL6_AstNode* function,size_t at,
    const xls_ir_persistent_segment* slot,xarray* edits)
{
    size_t n=slot->positionCount;
    if(!n || n>XLS_IR_PROJECT_LIMIT || at>module->nodeCount || n>module->nodeCount-at || !function ||
       (function->kind!=XL6_AST_FUNC && function->kind!=XL6_AST_EXPORT_FUNC))return 0;
    xls_ir_overlay p={.first=at,.at=at,.end=at+n,.module=module,.edits=edits};
    p.nodes=xrtCalloc(n,sizeof(*p.nodes));
    /* Optional children consume pointer slots even when they have no node. */
    p.edges=xrtCalloc(4*n,sizeof(*p.edges));
    xstrbuf key={0};XL6_AstNode* projected=NULL;
    int okay=p.nodes && p.edges && xlsIrExpressionProject(&p,function,0,&projected) &&
        p.at==p.end && p.count && xlsFrontendIrAstKey(&key,projected,XLS_IR_KEY_EXACT) &&
        xlsIrMemoEqual(&key,&slot->key);
    xrtStrBufFree(&key);xrtFree(p.nodes);xrtFree(p.edges);return okay;
}
static int xlsIrExpressionKeys(xls_ir_persistent_storage* v,const xls_ir_persistent_storage* prior,
    const XL6_IrModule* module,const XL6_AstNode* root,const xls_typed_module* input,
    size_t limit,xarray* changed)
{
    if(root->childCount==SIZE_MAX || prior->key.segments.Count!=root->childCount+1 || !root->children || !module->nodeCount ||
       !xrtArrayInit(&v->key.segments,sizeof(xls_ir_persistent_segment)) ||
       !xrtArrayResize(&v->key.segments,prior->key.segments.Count) ||
       !xrtArrayInit(&v->replacements,sizeof(xls_ir_replacement)))return 0;
    /* Copy the small overlay into this generation. The previous overlay
     * and all its text pointers may die as soon as this call returns. */
    for(size_t i=0;i<prior->replacements.Count;++i)
        if(!xrtArrayPush(&v->replacements,xrtArrayConstGet(&prior->replacements,i)))return 0;
    size_t bytes=sizeof(*v)+v->key.segments.Capacity*sizeof(xls_ir_persistent_segment);
    if(bytes>limit)return 0;
    XL6_AstNode envelope=*root;envelope.children=NULL;envelope.childCount=envelope.childCapacity=0;
    size_t at=1;xstrbuf scratch={0};
    for(size_t i=0;i<prior->key.segments.Count;++i){
        if(xlsFrontendCancelPoint(XLS_CANCEL_IR_PHASE,1))goto failed;
        const xls_ir_persistent_segment* old=xrtArrayConstGet(&prior->key.segments,i);
        const xls_ir_persistent_segment* base=xrtArrayConstGet(&v->backing->key.segments,i);
        xls_ir_persistent_segment* dest=xrtArrayGet(&v->key.segments,i);
        dest->positionCount=old->positionCount;
        dest->positionDelta=i && xlsActiveIrInput->lineOffsets ? xlsActiveIrInput->lineOffsets[i-1] : 0;
        if(!i || !xlsIrPersistentSameFunction(old,input,i-1)){
            if(!xlsIrPersistentKeyEncode(&scratch,root,&envelope,i,limit-bytes))goto failed;
            if(!xlsIrMemoEqual(&scratch,&old->key)){
                if(!i || !xlsIrExpressionSlot(module,root->children[i-1],at,old,&v->replacements) ||
                   !xrtArrayPush(changed,&i))goto failed;
                dest->key=scratch;scratch=(xstrbuf){0};
            }else{scratch.Size=0;scratch.Data[0]=0;}
        }
        if(!dest->key.Data){
            if(base->key.Data==old->key.Data)dest->key=base->key;
            else if(!xlsIrMemoData(&dest->key,old->key.Data,old->key.Size,limit-bytes))goto failed;
        }
        if(dest->key.Data!=base->key.Data){
            if(dest->key.Capacity>limit-bytes)goto failed;
            bytes+=dest->key.Capacity;
        }
        v->key.size+=dest->key.Size;
        if(old->positionCount>module->nodeCount-at)goto failed;
        at+=old->positionCount;
    }
    xrtStrBufFree(&scratch);
    if(!changed->Count || at!=module->nodeCount || v->replacements.Capacity>(limit-bytes)/sizeof(xls_ir_replacement))return 0;
    bytes+=v->replacements.Capacity*sizeof(xls_ir_replacement);
    bytes+=xlsIrPersistentBindKeys(&v->key,input,limit-bytes);
    v->metadataBytes=v->backing->metadataBytes+bytes;
    return 1;
failed:xrtStrBufFree(&scratch);return 0;
}
static xls_ir_result* xlsIrExpressionBuild(xls_typed_module* input,const xls_ir_result* previous,size_t bytes,
    const xls_entity_view* entities)
{
    const XL6_AstNode* root=xlsTypedModuleRoot(input);
    size_t limit=bytes<XLS_IR_PERSISTENT_BYTES ? bytes : XLS_IR_PERSISTENT_BYTES;
    const XL6_IrModule* m=&previous->module;
    if(!m->ready || m->stage!=XL6_IR_STAGE_TYPED || m->instructionCount || !m->nodes ||
       m->nodeCount>m->nodeCapacity || m->nodeCapacity>SIZE_MAX/sizeof(*m->nodes) ||
       !xlsFrontendIrResultPreparePersistent((xls_ir_result*)previous,limit))return NULL;
    xls_ir_persistent_storage* prior=xlsIrPersistentReady(previous);
    if(!prior)return NULL;
    xls_ir_persistent_storage* base=prior->backing ? prior->backing : prior;
    if(base->metadataBytes>=limit || base->backing)return NULL;
    xls_ir_result* result=xrtCalloc(1,sizeof(*result));if(!result)return NULL;
    xls_ir_persistent_storage* v=xrtCalloc(1,sizeof(*v));if(!v){xrtFree(result);return NULL;}
    xrtAtomic32Init(&v->references,1);xrtAtomic32Init(&result->persistentState,2);
    result->persistent=v;v->backing=xlsIrPersistentRetain(base);v->tables=base->tables;
    xarray changes={0};
    if(!xrtArrayInit(&changes,sizeof(size_t)) ||
       !xlsIrExpressionKeys(v,prior,m,root,input,limit-base->metadataBytes,&changes))goto failed;
    result->module=*m;
    result->module.nodes=xrtMalloc(m->nodeCapacity*sizeof(*m->nodes));
    if(!result->module.nodes)goto failed;
    memcpy(result->module.nodes,m->nodes,m->nodeCount*sizeof(*m->nodes));
    v->textNodes=prior->textNodes;v->textBytes=prior->textBytes;
    for(size_t i=0;i<v->replacements.Count;++i){
        xls_ir_replacement* row=xrtArrayGet(&v->replacements,i);
        if(row->at>=m->nodeCount || !result->module.nodes[row->at].text)goto failed;
        XL6_IrNode* node=result->module.nodes+row->at;
        v->textBytes=v->textBytes-strlen(node->text)+strlen(row->text);node->text=row->text;
    }
    if(!xlsIrPersistentModulePositions(&result->module,root,1,NULL,NULL,NULL,NULL))goto failed;
    XL6_DiagList diags;xl6DiagInit(&diags);
    int verified=xl6IrVerifyModule(&result->module,&diags) && !diags.count;xl6DiagFree(&diags);
    if(!verified || xlsFrontendCancelObserved())goto failed;
    xls_ir_entity_scope scope={xlsActiveIrEntities,root,entities};xlsActiveIrEntities=&scope;
    result->memo=xlsIrPersistentMemo(previous->memo,root,bytes);
    xlsActiveIrEntities=scope.previous;
    if(!result->memo || result->memo->entries.Count!=root->childCount)goto failed;
    /* Changed functions no longer have matching raw units. The derived
     * cache owns those units too, so drop it before removing their charge. */
#ifdef XLS_NATIVE_IR_DERIVED_PHASES
    xlsIrDerivedRelease(result->memo->derived);result->memo->derived=NULL;
    result->memo->bytes-=result->memo->derivedWork.bytes;
    result->memo->derivedWork=(xls_ir_derived_work){0};
#endif
    for(size_t k=0;k<changes.Count;++k){
        size_t i=*(size_t*)xrtArrayGet(&changes,k)-1;
        xls_ir_unit** unit=xrtArrayGet(&result->memo->entries,i);
        if(!unit)goto failed;
        if(*unit){result->memo->bytes-=(*unit)->bytes;xlsIrUnitRelease(*unit);*unit=NULL;}
        xls_ir_input_proof** proof=xrtArrayGet(&result->memo->inputs,i);
        if(proof && *proof){result->memo->bytes-=(*proof)->bytes;result->memo->inputWork.bytes-=(*proof)->bytes;xlsIrInputProofRelease(*proof);*proof=NULL;}
    }
    xrtArrayUnit(&changes);
    xlsIrPersistentOwnNodes(result,limit-v->metadataBytes,1);
    result->work.bytes=result->memo->bytes;result->work.textNodes=v->textNodes;result->work.textBytes=v->textBytes;
    result->persistentWork=(xls_ir_persistent_work){.reused=1,.verified=1,.nodesCopied=m->nodeCount,
      .tablesShared=1,.keyBytes=v->key.size,.metadataBytes=v->metadataBytes+(result->nodeStorage ? sizeof(xls_ir_node_storage):0)};
    return result;
failed:xrtArrayUnit(&changes);xlsFrontendIrResultDestroy(result);return NULL;
}
