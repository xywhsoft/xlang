/* Same C target overloads remain distinct logical signatures. The sole
 * source-kind substitution is bytes <-> Buffer for an identical readonly
 * Region; every producer, effect and owning edge stays invariant. */
static int xl6IrForeignRowsEqual(const void* data,size_t count,size_t stride,uint32 a,uint32 b)
{
    const unsigned char* bytes=data;size_t left=0,right=0;
    for(size_t i=0;i<count;++i){
        const unsigned char* row=bytes+i*stride;uint32 declaration;memcpy(&declaration,row,sizeof(declaration));
        if(declaration==b)++right;
        if(declaration!=a)continue;
        ++left;size_t matches=0;
        for(size_t j=0;j<count;++j){
            const unsigned char* other=bytes+j*stride;uint32 owner;memcpy(&owner,other,sizeof(owner));
            matches+=owner==b && !memcmp(row+sizeof(uint32),other+sizeof(uint32),stride-sizeof(uint32));
        }
        if(matches!=1)return 0;
    }
    return left==right;
}
#include "src/ir/xl6_ir_foreign_span_compat.c"
static int xl6IrForeignReadonlySpanInputCompatible(const XL6_IrModule* m,const XL6_IrCallTarget* a,const XL6_IrCallTarget* b,size_t p)
{return xl6IrForeignReadonlySpanByteInputCompatible(m,a,b,p);}
static int xl6IrForeignPackFieldsEqual(const XL6_IrModule* m,const XL6_IrCallTarget* a,const XL6_IrCallTarget* b)
{
    size_t left=0,right=0;
    for(size_t i=0;i<m->foreignPackFieldCount;++i){const XL6_ForeignPackFieldContract* row=&m->foreignPackFields[i];
        right+=row->declaration==b->declaration;if(row->declaration!=a->declaration)continue;
        ++left;size_t matches=0;
        for(size_t j=0;j<m->foreignPackFieldCount;++j){const XL6_ForeignPackFieldContract* other=&m->foreignPackFields[j];if(other->declaration!=b->declaration)continue;
            XL6_ForeignPackFieldContract x=*row,y=*other;x.declaration=y.declaration=0;
            x.recordParentIndexPlusOne=y.recordParentIndexPlusOne=0;
            if(x.logicalType!=y.logicalType){
                if(x.parameter!=y.parameter || x.kind!=y.kind ||
                    (x.kind!=XL6_FOREIGN_PACK_FIELD_SPAN_DATA && x.kind!=XL6_FOREIGN_PACK_FIELD_SPAN_COUNT) ||
                    !xl6IrForeignReadonlySpanInputCompatible(m,a,b,x.parameter))continue;
                x.logicalType=y.logicalType=0;
            }
            matches+=!memcmp(&x,&y,sizeof(x));
        }
        if(matches!=1)return 0;
    }
    return left==right;
}
static int xl6IrForeignOverloadMetadataEqualMode(const XL6_IrModule* m,const XL6_IrCallTarget* left,const XL6_IrCallTarget* right,int recordProjection)
{
    uint32 a=left->declaration,b=right->declaration;
#define XL6_EQUAL_ROWS(field,count) if(!xl6IrForeignRowsEqual(m->field,m->count,sizeof(*m->field),a,b))return 0
    XL6_EQUAL_ROWS(foreignOutputs,foreignOutputCount);
    const XL6_ForeignOwnedOutputContract* ao=xl6IrForeignOwnedOutputGet(m,left);
    const XL6_ForeignOwnedOutputContract* bo=xl6IrForeignOwnedOutputGet(m,right);
    if((ao!=NULL)!=(bo!=NULL))return 0;
    if(ao && !xl6ForeignOwnedOutputPhysicalEqual(ao,bo))return 0;
    XL6_EQUAL_ROWS(foreignOutputSizes,foreignOutputSizeCount);
    if(!recordProjection){XL6_EQUAL_ROWS(foreignOutputViews,foreignOutputViewCount);}
    XL6_EQUAL_ROWS(foreignOutputRecords,foreignOutputRecordCount);
    if(!recordProjection){XL6_EQUAL_ROWS(foreignOutputFields,foreignOutputFieldCount);}
    XL6_EQUAL_ROWS(foreignPacks,foreignPackCount);
    XL6_EQUAL_ROWS(foreignArrayGroups,foreignArrayGroupCount);
    XL6_EQUAL_ROWS(foreignArrayInputs,foreignArrayInputCount);
    {
        size_t lc=0,rc=0;
        for(size_t i=0;i<m->foreignArrayFieldCount;++i){const XL6_ForeignArrayFieldContract* row=&m->foreignArrayFields[i];
            rc+=row->declaration==b;if(row->declaration!=a)continue;
            ++lc;size_t matches=0;
            for(size_t j=0;j<m->foreignArrayFieldCount;++j){const XL6_ForeignArrayFieldContract* other=&m->foreignArrayFields[j];if(other->declaration!=b)continue;
                XL6_ForeignArrayFieldContract x=*row,y=*other;x.declaration=y.declaration=0;
                if(x.kind==XL6_FOREIGN_ARRAY_ELEMENT_SPAN && y.kind==x.kind){x.arrayType=y.arrayType=x.elementType=y.elementType=0;x.profile=y.profile=0;}
                matches+=!memcmp(&x,&y,sizeof(x));}
            if(matches!=1)return 0;
        }
        if(lc!=rc)return 0;
    }
    XL6_EQUAL_ROWS(foreignFixedInputs,foreignFixedInputCount);
    if(!xl6IrForeignPackFieldsEqual(m,left,right))return 0;
    XL6_EQUAL_ROWS(foreignPointerQualifiers,foreignPointerQualifierCount);
    XL6_EQUAL_ROWS(foreignValues,foreignValueCount);
    XL6_EQUAL_ROWS(foreignCallbackSpans,foreignCallbackSpanCount);
    XL6_EQUAL_ROWS(foreignFieldLengths,foreignFieldLengthCount);
    XL6_EQUAL_ROWS(foreignFieldCalls,foreignFieldCallCount);
    XL6_EQUAL_ROWS(foreignFunctionHeaders,foreignFunctionHeaderCount);
    XL6_EQUAL_ROWS(foreignStorage,foreignStorageCount);
    XL6_EQUAL_ROWS(foreignRetains,foreignRetainCount);
#undef XL6_EQUAL_ROWS
    return 1;
}
static int xl6IrForeignOverloadMetadataEqual(const XL6_IrModule* m,const XL6_IrCallTarget* left,const XL6_IrCallTarget* right)
{return xl6IrForeignOverloadMetadataEqualMode(m,left,right,0);}
static int xl6IrForeignRegionEqual(const XL6_ForeignRegionContract* a,const XL6_ForeignRegionContract* b)
{
    return a && b && a->physicalIndex==b->physicalIndex && a->parameter==b->parameter && a->unitBytes==b->unitBytes &&
        a->access==b->access && a->nullable==b->nullable && !memcmp(&a->width,&b->width,sizeof(a->width)) &&
        !memcmp(&a->height,&b->height,sizeof(a->height)) && !memcmp(&a->stride,&b->stride,sizeof(a->stride));
}
static int xl6IrForeignManagedInputCompatible(const XL6_IrModule* module,const XL6_IrCallTarget* a,const XL6_IrCallTarget* b,size_t p)
{
    const XL6_IrType* left=xl6IrTypeGet(&module->types,a->parameterTypes[p]);const XL6_IrType* right=xl6IrTypeGet(&module->types,b->parameterTypes[p]);
    int ownedAliases=left && right && left->foreignLifetime==XL6_FOREIGN_LIFETIME_OWNED && right->foreignLifetime==left->foreignLifetime &&
        left->foreignOwner==right->foreignOwner &&
        ((left->foreignScope==right->foreignScope) || (left->foreignScope && right->foreignScope && !strcmp(left->foreignScope,right->foreignScope))) &&
        ((left->foreignWatch==right->foreignWatch) || (left->foreignWatch && right->foreignWatch && !strcmp(left->foreignWatch,right->foreignWatch))) &&
        ((left->foreignDomain==right->foreignDomain) || (left->foreignDomain && right->foreignDomain && !strcmp(left->foreignDomain,right->foreignDomain)));
    return left && right && left->kind==XL6_IR_TYPE_CLASS && right->kind==XL6_IR_TYPE_CLASS &&
        a->parameterAbis[p]==XL6_IR_PARAMETER_ABI_BORROW && b->parameterAbis[p]==XL6_IR_PARAMETER_ABI_BORROW &&
        a->parameterPhysicalAbis[p]==XL6_IR_CALL_PARAMETER_PHYSICAL_FOREIGN_VIEW_BORROW &&
        b->parameterPhysicalAbis[p]==XL6_IR_CALL_PARAMETER_PHYSICAL_FOREIGN_VIEW_BORROW &&
        xl6IrForeignManagedViewParameter(module,a,p) && xl6IrForeignManagedViewParameter(module,b,p) &&
        ((left->foreignLifetime==XL6_FOREIGN_LIFETIME_OWNED && right->foreignLifetime==XL6_FOREIGN_LIFETIME_CALLBACK) ||
         (right->foreignLifetime==XL6_FOREIGN_LIFETIME_OWNED && left->foreignLifetime==XL6_FOREIGN_LIFETIME_CALLBACK) || ownedAliases) &&
        left->foreignHeader && right->foreignHeader && !strcmp(left->cName,right->cName) && !strcmp(left->foreignHeader,right->foreignHeader);
}
static int xl6IrForeignArraySpanInputCompatible(const XL6_IrModule* m,const XL6_IrCallTarget* a,const XL6_IrCallTarget* b,size_t p)
{
    const XL6_ForeignArrayGroupContract* x=xl6IrForeignArrayParameter(m,a,p);const XL6_ForeignArrayGroupContract* y=xl6IrForeignArrayParameter(m,b,p);
    if(!x || !y || p>=x->sizeParameter || p>=y->sizeParameter || x->firstParameter!=y->firstParameter ||
        !xl6IrForeignArrayGroupsMatch(m,a) || !xl6IrForeignArrayGroupsMatch(m,b))return 0;
    XL6_ForeignArrayInputContract u,v;
    return xl6IrForeignArrayColumn(m,x,p-x->firstParameter,&u,NULL) && xl6IrForeignArrayColumn(m,y,p-y->firstParameter,&v,NULL) &&
        u.kind==XL6_FOREIGN_ARRAY_ELEMENT_SPAN && v.kind==u.kind && !strcmp(u.elementCName,v.elementCName);
}
#include "src/ir/xl6_ir_foreign_null_compat.c"
#include "src/ir/xl6_ir_foreign_projection_compat.c"
static int xl6IrForeignOverloadsCompatible(const XL6_IrModule* module,const XL6_IrCallTarget* a,const XL6_IrCallTarget* b)
{
    const XL6_ForeignOwnedOutputContract* ao=xl6IrForeignOwnedOutputGet(module,a);
    const XL6_ForeignOwnedOutputContract* bo=xl6IrForeignOwnedOutputGet(module,b);
    int ownedAdmissions=ao && bo && ao->kind!=bo->kind;
    const XL6_ForeignOutputRecordContract* ar=xl6IrForeignOutputRecordGet(module,a);
    const XL6_ForeignOutputRecordContract* br=xl6IrForeignOutputRecordGet(module,b);
    int recordProjection=ar && br && a->returnType!=b->returnType;
    if(!ownedAdmissions && !recordProjection){
    int nullCompatibility=xl6IrForeignNullPhysicalCompatible(module,a,b);
    if(nullCompatibility>=0)return nullCompatibility;
    int projectionCompatibility=xl6IrForeignProjectionCompatible(module,a,b);
    if(projectionCompatibility>=0)return projectionCompatibility;
    }
    const XL6_IrNode* left=xl6IrNodeGet(module,a->declaration);const XL6_IrNode* right=xl6IrNodeGet(module,b->declaration);
    if(!left || !right)return 0;
    XL6_ForeignCallFacts af=left->foreignCall,bf=right->foreignCall;
    if(ownedAdmissions)af.valueOutput=bf.valueOutput=XL6_FOREIGN_VALUE_OUTPUT_OWNED_BYTES_STATUS;
    if(recordProjection){
        const char* ah=xl6IrNullHeader(module,left,a->declaration);const char* bh=xl6IrNullHeader(module,right,b->declaration);
        if(left->sourceKind!=right->sourceKind || left->declarationOwnerType!=right->declarationOwnerType ||
            !ah || !bh || strcmp(ah,bh) || !(left->flags&XL6_AST_FLAG_FOREIGN_NO_RAISE))return 0;
        af.valueOutput&=~XL6_FOREIGN_VALUE_OUTPUT_VIEW_CONVERTED;
        bf.valueOutput&=~XL6_FOREIGN_VALUE_OUTPUT_VIEW_CONVERTED;
    }
    if(!xl6ForeignCallFactsPhysicalEqual(af,bf) ||
        ((left->flags^right->flags)&(XL6_AST_FLAG_STATIC|XL6_AST_FLAG_FOREIGN_OWNED_STRING|XL6_AST_FLAG_FOREIGN_PURE|
            XL6_AST_FLAG_FOREIGN_NO_RAISE|XL6_AST_FLAG_FOREIGN_NONBLOCKING)) ||
        a->foreignOperationAbi!=b->foreignOperationAbi || (!ownedAdmissions && !recordProjection && a->returnType!=b->returnType) || a->resultPhysicalAbi!=b->resultPhysicalAbi ||
        a->resultConversionAbi!=b->resultConversionAbi || a->resultCAbi!=b->resultCAbi || a->outputResultAbi!=b->outputResultAbi ||
        a->nativeSuccessCode!=b->nativeSuccessCode || a->resultPhysicalFieldDeclaration!=b->resultPhysicalFieldDeclaration ||
        a->resultPhysicalDestroySymbol!=b->resultPhysicalDestroySymbol ||
        (a->errorAbi!=b->errorAbi && !af.dataSnapshotCount && !bf.dataSnapshotCount) || a->effectAbi!=b->effectAbi ||
        a->parameterCount!=b->parameterCount || a->variadicAbi!=b->variadicAbi || a->nativeContextAbi!=b->nativeContextAbi ||
        a->nativeServicesRequired!=b->nativeServicesRequired || a->nativeResultAbi!=b->nativeResultAbi ||
        !xl6IrForeignOverloadMetadataEqualMode(module,a,b,recordProjection))return 0;
    for(size_t p=0;p<a->parameterCount;++p){
        const XL6_ForeignRegionContract* x=xl6IrForeignRegionGet(module,a,p);const XL6_ForeignRegionContract* y=xl6IrForeignRegionGet(module,b,p);
        if((x!=NULL)!=(y!=NULL) || (x && !xl6IrForeignRegionEqual(x,y)) ||
            (a->parameterAbis[p]!=b->parameterAbis[p] && !xl6IrForeignReadonlySpanInputCompatible(module,a,b,p)) || a->parameterPhysicalAbis[p]!=b->parameterPhysicalAbis[p] ||
            a->parameterConstraintAbis[p]!=b->parameterConstraintAbis[p])return 0;
        if(a->parameterTypes[p]!=b->parameterTypes[p]){
            const XL6_IrType* lt=xl6IrTypeGet(&module->types,a->parameterTypes[p]);const XL6_IrType* rt=xl6IrTypeGet(&module->types,b->parameterTypes[p]);
            if(!xl6IrForeignManagedInputCompatible(module,a,b,p) && !xl6IrForeignReadonlySpanInputCompatible(module,a,b,p) && !xl6IrForeignArraySpanInputCompatible(module,a,b,p) && (!x || x->access!=XL6_FOREIGN_REGION_ACCESS_READ || !lt || !rt ||
                !((lt->cAbi==XL6_IR_C_ABI_MANAGED_BYTES && xl6IrForeignRegionBufferField(module,b,p)) ||
                  (rt->cAbi==XL6_IR_C_ABI_MANAGED_BYTES && xl6IrForeignRegionBufferField(module,a,p)))))return 0;
        }else if(a->parameterPhysicalFieldDeclarations[p]!=b->parameterPhysicalFieldDeclarations[p])return 0;
        const XL6_ForeignRegionObserverContract* xo=xl6IrForeignRegionObserverGet(module,a,p);
        const XL6_ForeignRegionObserverContract* yo=xl6IrForeignRegionObserverGet(module,b,p);
        if((xo!=NULL)!=(yo!=NULL) || (xo && (xo->querySymbol!=yo->querySymbol || xo->recordType!=yo->recordType ||
            xo->inputCount!=yo->inputCount || memcmp(xo->parameters,yo->parameters,sizeof(xo->parameters)) ||
            memcmp(xo->physicalInputs,yo->physicalInputs,sizeof(xo->physicalInputs)))))return 0;
        const XL6_ForeignParameterContract* xp=xl6IrForeignParameterGet(module,a,p);const XL6_ForeignParameterContract* yp=xl6IrForeignParameterGet(module,b,p);
        if((xp!=NULL)!=(yp!=NULL) || (xp && (xp->kind!=yp->kind || strcmp(xp->pointerCName,yp->pointerCName) ||
            strcmp(xp->elementCName,yp->elementCName) || strcmp(xp->header,yp->header) || xp->countAbi!=yp->countAbi || xp->readOnly!=yp->readOnly ||
            strcmp(xp->callbackOwnerCName,yp->callbackOwnerCName) || xp->callbackOwnerIndexPlusOne!=yp->callbackOwnerIndexPlusOne ||
            xp->callbackFailureCode!=yp->callbackFailureCode || xp->callbackUserMode!=yp->callbackUserMode || xp->callbackResultKind!=yp->callbackResultKind ||
            xp->spanLimitIndexPlusOne!=yp->spanLimitIndexPlusOne)))return 0;
    }
    return 1;
}
static int xl6IrVerifyForeignOverloads(const XL6_IrModule* module,XL6_DiagList* diags)
{
    /* Keep the original declaration order within a C entry. A failed
     * optional index allocation falls back to the same pairwise verifier. */
    typedef struct { size_t first, last; } Overloads;
    xmap names = {0};
    size_t* next = module->callTargetCount > 16 && module->callTargetCount <= SIZE_MAX / sizeof(size_t)
        ? xrtMalloc(module->callTargetCount * sizeof(size_t)) : NULL;
    int initialized = next && xrtMapInit(&names, sizeof(Overloads));
    int indexed = initialized;
    int ok = 1;
    for(size_t i=0;i<module->callTargetCount;++i){
        const XL6_IrCallTarget* a=&module->callTargets[i];const XL6_IrNode* left=xl6IrNodeGet(module,a->declaration);
        if(a->kind!=XL6_IR_CALL_TARGET_EXTERN_C || !left || !xl6IrForeignOperationInvokesFunction(a->foreignOperationAbi))continue;
        size_t first = 0;
        if (indexed) {
            bool added;
            Overloads* group = xrtMapGetOrAdd(&names,
                (xbytesview){a->cName, strlen(a->cName)}, &added);
            if (!group) indexed = 0;
            else {
                if (added) group->first = i;
                else next[group->last] = i;
                group->last = i;
                first = group->first;
            }
        }
        for(size_t j=first;j<i;j=indexed ? next[j] : j+1){
            const XL6_IrCallTarget* b=&module->callTargets[j];const XL6_IrNode* right=xl6IrNodeGet(module,b->declaration);
            if(b->kind!=XL6_IR_CALL_TARGET_EXTERN_C || !right || a->declaration==b->declaration || strcmp(a->cName,b->cName) ||
                left->sourceKind!=right->sourceKind || left->declarationOwnerType!=right->declarationOwnerType ||
                a->foreignOperationAbi!=b->foreignOperationAbi)continue;
            int lifetimeVariants=0,policyInputVariants=0;
            if(b->kind==XL6_IR_CALL_TARGET_EXTERN_C && a->parameterCount==b->parameterCount)
                for(size_t p=0;p<a->parameterCount;++p){
                    const XL6_IrType* lt=xl6IrTypeGet(&module->types,a->parameterTypes[p]);const XL6_IrType* rt=xl6IrTypeGet(&module->types,b->parameterTypes[p]);
                    if(lt && rt && lt->foreignHeader && rt->foreignHeader && lt->foreignLifetime!=rt->foreignLifetime)lifetimeVariants=1;
                    /* Existing same-policy input/result specializations keep
                     * their producer contract. New policy-only input aliases
                     * need this separate physical/effect agreement check. */
                    if(lt && rt && lt->foreignHeader && rt->foreignHeader && lt->foreignPolicy && rt->foreignPolicy &&
                        strcmp(lt->foreignPolicy,rt->foreignPolicy) && lt->foreignLifetime==XL6_FOREIGN_LIFETIME_OWNED &&
                        rt->foreignLifetime==XL6_FOREIGN_LIFETIME_OWNED)policyInputVariants=1;
                }
            int retainedOutputs=0;
            for(size_t o=0;o<module->foreignOutputViewCount;++o)
                if((module->foreignOutputViews[o].declaration==a->declaration || module->foreignOutputViews[o].declaration==b->declaration) &&
                    (module->foreignOutputViews[o].conversion==XL6_FOREIGN_OUTPUT_CONVERSION_RETAINED_NATIVE ||
                     module->foreignOutputViews[o].conversion==XL6_FOREIGN_OUTPUT_CONVERSION_OWNED_VALUE))retainedOutputs=1;
            int spans=0;
            for(size_t p=0;p<module->foreignParameterCount;++p)
                if((module->foreignParameters[p].declaration==a->declaration || module->foreignParameters[p].declaration==b->declaration) &&
                    module->foreignParameters[p].kind==XL6_FOREIGN_PARAMETER_SPAN)spans=1;
            if(left->sourceKind!=XL6_AST_NATIVE_EXTERN_FUNC && !spans && !xl6ForeignInputHasRegions(left->foreignCall.inputMappingFacts) &&
                !xl6ForeignInputHasRegions(right->foreignCall.inputMappingFacts) && !xl6ForeignInputHasPacks(left->foreignCall.inputMappingFacts) &&
                !xl6ForeignInputHasPacks(right->foreignCall.inputMappingFacts) &&
                !xl6ForeignInputHasFixedInputs(left->foreignCall.inputMappingFacts) && !xl6ForeignInputHasFixedInputs(right->foreignCall.inputMappingFacts) &&
                !xl6ForeignValueOutputIsRecord(left->foreignCall.valueOutput) &&
                !xl6ForeignValueOutputIsRecord(right->foreignCall.valueOutput) && !lifetimeVariants && !policyInputVariants && !retainedOutputs)continue;
            if(!xl6IrForeignOverloadsCompatible(module,a,b)){
                ok = xl6IrDiag(diags,NULL,"native target overloads disagree on their sealed physical, effect or ownership contract");
                break;
            }
        }
        if (!ok) break;
    }
    if (initialized) xrtMapUnit(&names);
    xrtFree(next);
    return ok;
}
