/* Checked typed IR only. The native builder copies integer operand text
 * verbatim. For an exact signed arithmetic operand or local initializer
 * in its own storage domain the value selects no conversion, call, default
 * argument, layout or control-flow table. Verify *all* other typed input
 * bytes. Only audited direct returns and local initializers can inherit
 * verification from a checked owner. Otherwise verify the copied module.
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
        if(!op || (op->kind!=XL6_IR_NODE_BINARY && op->sourceKind!=XL6_AST_VAR_DECL))return 0;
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
/* The typed compiler records an explicit local initializer by node ID.
 * Only admit a direct ordinary block declaration in exactly the literal's
 * storage domain. Reject constants, fields, defaults and conversions. */
static int xlsIrExpressionParent(const XL6_IrModule* m,const XL6_IrNode* literal,XL6_IrNodeId id)
{
    const XL6_IrNode* parent=xl6IrNodeGet(m,literal->parent);
    if(!parent)return 0;
    if(parent->kind==XL6_IR_NODE_VALUE_DECL && parent->sourceKind==XL6_AST_VAR_DECL){
        const XL6_IrNode* block=xl6IrNodeGet(m,parent->parent);
        if(!block || block->kind!=XL6_IR_NODE_BLOCK || !parent->symbol ||
           (parent->flags&XL6_AST_FLAG_STATIC) || parent->storageType!=literal->storageType)return 0;
        const XL6_IrValueInitializer* init=xl6IrValueInitializerGet(m,literal->parent);
        /* The IR classifier records INVALID (no conversion) for identical types. */
        return init && init->expression==id && init->type==literal->storageType &&
            init->abi==XL6_IR_INITIALIZER_EXPLICIT && init->runtimeOp==XL6_IR_RUNTIME_NONE &&
            init->errorAbi==XL6_IR_ERROR_ABI_NO_RAISE &&
            init->scalarConversionAbi==XL6_IR_SCALAR_CONVERSION_INVALID;
    }
    if(parent->sourceKind!=XL6_AST_BINARY || parent->kind!=XL6_IR_NODE_BINARY ||
       (parent->opcode!=XL6_IR_OPCODE_ADD && parent->opcode!=XL6_IR_OPCODE_SUB && parent->opcode!=XL6_IR_OPCODE_MUL) ||
       parent->operatorExecutionType!=literal->storageType || parent->childCount!=2 ||
       parent->firstChild>m->childCount || m->childCount-parent->firstChild<2 || !m->children)return 0;
    size_t side=m->children[parent->firstChild]==id ? 0 : 1;
    return m->children[parent->firstChild+side]==id &&
        parent->operatorOperandAbis[side]==XL6_IR_OPERATOR_OPERAND_EXACT;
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
        const XL6_IrType* t=xl6IrTypeGet(&p->module->types,prior->type);
        uint64_t before,after;
        if(!t || t->kind!=XL6_IR_TYPE_BUILTIN || t->cAbi!=XL6_IR_C_ABI_I64 ||
           prior->type!=prior->storageType || !xlsIrExpressionParent(p->module,prior,(XL6_IrNodeId)(at+1)) ||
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
#ifdef XLS_IR_TYPED_OPERAND_CERTIFICATE
static XL6_IrOperatorOperandAbi xl6IrClassifyOperatorOperandAbi(const XL6_IrModule*,const XL6_IrNode*,size_t);
static XL6_IrErrorAbi xl6IrClassifyOperatorErrorAbi(const XL6_IrModule*,const XL6_IrNode*);
static XL6_IrTypeId xl6IrClassifyOperatorExecutionType(const XL6_IrModule*,const XL6_IrNode*);

static int xlsIrSmallDecimal(const XL6_IrModule* m,XL6_IrNodeId id,size_t width)
{
    const XL6_IrNode* n=xl6IrNodeGet(m,id);
    if(!n || !width || width>3 || (width>1 && n->text[0]=='0'))return 0;
    for(size_t i=0;i<width;++i)if(n->text[i]<'0' || n->text[i]>'9')return 0;
    uint64_t magnitude=0;int negative=0;
    return xl6IrContextualIntegerLiteralValue(m,id,n->type,&magnitude,&negative) &&
        !negative && magnitude<=127 && xl6IrOpcodeFromKindText(n->sourceKind,n->text)==n->opcode;
}
static XL6_IrNodeId xl6IrValueDeclarationExplicitInitializer(const XL6_IrModule*,const XL6_IrNode*);
static int xl6IrValueDeclarationUsesInitializerAbi(const XL6_IrNode*);

/* The pinned typed verifier derives a local initializer from the explicit
 * child ID and the source and destination storage types. The projected key
 * preserves the declaration, bindings and types. Independently recover the
 * written child and conversion with the compiler helpers. The parent proof
 * also requires the original explicit, no-raise, no-runtime-op table row.
 * A literal in another expression, a field or a default never qualifies. */
static int xlsIrLocalInitializerVerified(const XL6_IrModule* m,const XL6_IrNode* decl,
    const XL6_IrNode* literal,XL6_IrNodeId id)
{
    if(decl->sourceKind!=XL6_AST_VAR_DECL || decl->kind!=XL6_IR_NODE_VALUE_DECL ||
       decl->childCount!=2 || !decl->text || !*decl->text ||
       !xlsIrExpressionParent(m,literal,id) || !xl6IrValueDeclarationUsesInitializerAbi(decl) ||
       xl6IrValueDeclarationExplicitInitializer(m,decl)!=id)return 0;
    const XL6_IrNode* block=xl6IrNodeGet(m,decl->parent);
    const XL6_IrNode* fn=block ? xl6IrNodeGet(m,block->parent) : NULL;
    if(!fn || block->sourceKind!=XL6_AST_BLOCK || fn->kind!=XL6_IR_NODE_FUNC_DECL ||
       (fn->sourceKind!=XL6_AST_FUNC && fn->sourceKind!=XL6_AST_EXPORT_FUNC) ||
       fn->parent!=m->root)return 0;
    const XL6_IrType* source=xl6IrTypeGet(&m->types,literal->storageType);
    const XL6_IrType* target=xl6IrTypeGet(&m->types,decl->storageType);
    return source && source==target &&
        xl6IrClassifyScalarConversionAbi(source,target)==XL6_IR_SCALAR_CONVERSION_INVALID;
}
/* Called only after the exact projected keys matched and a byte copy of
 * the checked nodes was patched exclusively at these text pointers. The
 * typed verifier can observe an integer spelling through conversions,
 * overloads and initializer graphs. Prove the direct local initializer
 * or reclassify both operands and the result of a direct return. Even
 * relocation must pass the ordinary full verifier. */
static int xlsIrExpressionVerified(const xls_ir_result* previous,const XL6_IrModule* m,const xarray* edits)
{
    const XL6_IrModule* old=&previous->module;
    const xls_ir_node_storage* owner=previous->nodeStorage;
    if(!owner || owner->nodes!=old->nodes || owner->count!=old->nodeCount ||
       owner->capacity!=old->nodeCapacity || !owner->positionsMatchKey)return 0;
    size_t changed=0;
    for(size_t i=0;i<edits->Count;++i){
        const xls_ir_replacement* row=xrtArrayConstGet(edits,i);
        if(row->at>=m->nodeCount || xlsFrontendCancelPoint(XLS_CANCEL_IR_NODE,0))return 0;
        const XL6_IrNode *before=old->nodes+row->at,*n=m->nodes+row->at;
        if(n->text!=row->text || !before->text)return 0;
        if(!strcmp(n->text,before->text))continue;
        XL6_IrNodeId id=(XL6_IrNodeId)(row->at+1);
        size_t width=strlen(n->text);
        const XL6_IrType* type=xl6IrTypeGet(&m->types,n->type);
        const XL6_IrNode* op=xl6IrNodeGet(m,n->parent);
        if(n->kind!=XL6_IR_NODE_LITERAL || n->sourceKind!=XL6_AST_INT || n->childCount ||
           n->literalData || n->callKind!=XL6_SEM_CALL_NONE || n->symbol || n->type!=n->storageType ||
           !type || type->kind!=XL6_IR_TYPE_BUILTIN || type->cAbi!=XL6_IR_C_ABI_I64 ||
           type->integerTarget!=XL6_IR_INTEGER_TARGET_SIGNED_64 || strlen(before->text)!=width ||
           !xlsIrSmallDecimal(old,id,width) || !xlsIrSmallDecimal(m,id,width) || !op)return 0;
        if(op->kind==XL6_IR_NODE_VALUE_DECL){
            if(!xlsIrLocalInitializerVerified(m,op,n,id))return 0;
            ++changed;
            continue;
        }
        if(op->kind!=XL6_IR_NODE_BINARY || op->callKind!=XL6_SEM_CALL_NONE ||
           op->type!=n->type || op->storageType!=n->type || !xlsIrExpressionParent(m,n,id) ||
           xl6IrClassifyOperatorExecutionType(m,op)!=op->operatorExecutionType ||
           xl6IrClassifyOperatorErrorAbi(m,op)!=op->operatorErrorAbi)return 0;
        for(size_t side=0;side<2;++side)
            if(op->operatorOperandAbis[side]!=XL6_IR_OPERATOR_OPERAND_EXACT ||
               xl6IrClassifyOperatorOperandAbi(m,op,side)!=op->operatorOperandAbis[side])return 0;
        const XL6_IrNode* ret=xl6IrNodeGet(m,op->parent);
        const XL6_IrNode* block=ret ? xl6IrNodeGet(m,ret->parent) : NULL;
        const XL6_IrNode* fn=block ? xl6IrNodeGet(m,block->parent) : NULL;
        if(!fn || ret->kind!=XL6_IR_NODE_RETURN || ret->sourceKind!=XL6_AST_RETURN ||
           block->kind!=XL6_IR_NODE_BLOCK || block->sourceKind!=XL6_AST_BLOCK ||
           fn->kind!=XL6_IR_NODE_FUNC_DECL || fn->parent!=m->root ||
           (fn->sourceKind!=XL6_AST_FUNC && fn->sourceKind!=XL6_AST_EXPORT_FUNC))return 0;
        ++changed;
    }
    return changed!=0;
}
#endif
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
    int full=1;
#ifdef XLS_IR_TYPED_OPERAND_CERTIFICATE
    if(xlsIrExpressionVerified(previous,&result->module,&v->replacements) &&
       xlsIrPersistentModulePositions(&result->module,root,0,NULL,NULL,NULL,NULL))full=0;
    if(xlsFrontendCancelObserved())goto failed;
#endif
    if(full){
        if(!xlsIrPersistentModulePositions(&result->module,root,1,NULL,NULL,NULL,NULL))goto failed;
        XL6_DiagList diags;xl6DiagInit(&diags);
        int verified=xl6IrVerifyModule(&result->module,&diags) && !diags.count;xl6DiagFree(&diags);
        if(!verified || xlsFrontendCancelObserved())goto failed;
    }else if(xlsFrontendCancelPoint(XLS_CANCEL_IR_VERIFY,1))goto failed;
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
    result->persistentWork=(xls_ir_persistent_work){.reused=1,.verified=full,.nodesCopied=m->nodeCount,
      .tablesShared=1,.keyBytes=v->key.size,.metadataBytes=v->metadataBytes+(result->nodeStorage ? sizeof(xls_ir_node_storage):0)};
    return result;
failed:xrtArrayUnit(&changes);xlsFrontendIrResultDestroy(result);return NULL;
}
