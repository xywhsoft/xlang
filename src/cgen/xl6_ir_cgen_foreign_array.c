/* Typed synchronous Array projection. The business producer is called once;
 * all storage, snapshots and element pins are prepared before it is reached. */
static const char* xl6IrCgenNativeSlotTypeExpr(XL6_IrNativeSlotAbi);
static const char* xl6IrCgenArrayLengthMax(const char* ctype)
{return !strcmp(ctype,"int") ? "INT_MAX":!strcmp(ctype,"uint32_t") ? "UINT32_MAX":!strcmp(ctype,"uint64_t") ? "UINT64_MAX":"SIZE_MAX";}
static void xl6IrCgenArrayPackDisjoint(XL6_Output* out,const char* record,const char* a,const char* b)
{
    xl6OutputPrintf(out,"XLIR_NATIVE_ASSERT((offsetof(%s,%s)+sizeof(((%s*)0)->%s)<=offsetof(%s,%s)) || "
        "(offsetof(%s,%s)+sizeof(((%s*)0)->%s)<=offsetof(%s,%s)), \"native descriptor Array fields disjoint\");\n",
        record,a,record,a,record,b,record,b,record,b,record,a);
}
static int xl6IrCgenArrayPackProof(XL6_Output* out,const XL6_IrModule* m,const XL6_IrCallTarget* t,
    const XL6_ForeignArrayGroupContract* group)
{
    if(!group->packPhysicalIndexPlusOne)return 1;
    const XL6_ForeignPackContract* pack=xl6IrForeignPackGet(m,t,group->packPhysicalIndexPlusOne-1);
    if(!pack || !group->recordCName[0])return 0;
    xl6OutputPrintf(out,"XLIR_NATIVE_ASSERT(XLIR_NATIVE_IS_TYPE(((%s*)0)->%s,const %s*), \"native descriptor Array pointer ABI\");\n"
        "XLIR_NATIVE_ASSERT(XLIR_NATIVE_IS_TYPE(((%s*)0)->%s,%s), \"native descriptor Array count ABI\");\n",
        pack->recordCName,group->packDataField,group->recordCName,
        pack->recordCName,group->packCountField,xl6ForeignSpanCountCName(group->countAbi));
    xl6IrCgenArrayPackDisjoint(out,pack->recordCName,group->packDataField,group->packCountField);
    const char* paths[2]={group->packDataField,group->packCountField};
    for(size_t d=0;d<2;++d){
        for(size_t f=0;f<m->foreignPackFieldCount;++f){const XL6_ForeignPackFieldContract* field=&m->foreignPackFields[f];
            if(field->declaration==t->declaration && field->packPhysicalIndex==pack->physicalIndex && field->kind!=XL6_FOREIGN_PACK_FIELD_RECORD)
                xl6IrCgenArrayPackDisjoint(out,pack->recordCName,paths[d],field->field);
        }
        if(pack->callbackOwnerPhysicalIndexPlusOne)xl6IrCgenArrayPackDisjoint(out,pack->recordCName,paths[d],pack->callbackUserField);
        for(size_t g=0;g<m->foreignArrayGroupCount;++g){const XL6_ForeignArrayGroupContract* other=&m->foreignArrayGroups[g];
            if(other==group || other->declaration!=t->declaration || other->packPhysicalIndexPlusOne!=group->packPhysicalIndexPlusOne)continue;
            xl6IrCgenArrayPackDisjoint(out,pack->recordCName,paths[d],other->packDataField);
            xl6IrCgenArrayPackDisjoint(out,pack->recordCName,paths[d],other->packCountField);
        }
    }
    return !xl6OutputHasFailed(out);
}
static void xl6IrCgenArrayRecordProof(XL6_Output* out,const XL6_IrModule* m,const XL6_IrCallTarget* t,
    const XL6_ForeignArrayGroupContract* group)
{
    const char* record=group->recordCName;
    for(size_t i=0;i<m->foreignArrayFieldCount;++i){const XL6_ForeignArrayFieldContract* row=&m->foreignArrayFields[i];
        if(row->declaration!=t->declaration || row->groupPhysicalIndex!=group->physicalIndex)continue;
        if(row->kind==XL6_FOREIGN_ARRAY_ELEMENT_SIZE)xl6OutputPrintf(out,
            "XLIR_NATIVE_ASSERT(XLIR_NATIVE_IS_TYPE(((%s*)0)->%s,%s), \"native Array nested sizeof field ABI\");\n"
            "XLIR_NATIVE_ASSERT(sizeof(((%s*)0)->%.*s)<=%s, \"native Array nested sizeof field range\");\n",
            record,row->field,row->lengthCName,record,(int)xl6ForeignPackParentLength(row->field),row->field,
            xl6IrCgenArrayLengthMax(row->lengthCName));
        const char* paths[2]={row->field,row->lengthField};
        for(size_t p=0;p<2 && *paths[p];++p){
            if(group->sizeField[0])xl6IrCgenArrayPackDisjoint(out,record,paths[p],group->sizeField);
            if(p)xl6IrCgenArrayPackDisjoint(out,record,paths[0],paths[p]);
            for(size_t j=0;j<i;++j){const XL6_ForeignArrayFieldContract* old=&m->foreignArrayFields[j];
                if(old->declaration!=t->declaration || old->groupPhysicalIndex!=group->physicalIndex)continue;
                xl6IrCgenArrayPackDisjoint(out,record,paths[p],old->field);
                if(old->lengthField[0])xl6IrCgenArrayPackDisjoint(out,record,paths[p],old->lengthField);
            }
        }
    }
}
static void xl6IrCgenArrayRecordSizes(XL6_Output* out,const XL6_IrModule* m,const XL6_IrCallTarget* t,
    const XL6_ForeignArrayGroupContract* group)
{
    unsigned k=group->physicalIndex;
    if(group->sizeField[0])xl6OutputPrintf(out,
        "    native_array_record_%u[native_array_i].%s=(%s)sizeof(%s);\n",
        k,group->sizeField,group->sizeCName,group->recordCName);
    for(size_t i=0;i<m->foreignArrayFieldCount;++i){const XL6_ForeignArrayFieldContract* row=&m->foreignArrayFields[i];
        if(row->declaration!=t->declaration || row->groupPhysicalIndex!=k || row->kind!=XL6_FOREIGN_ARRAY_ELEMENT_SIZE)continue;
        xl6OutputPrintf(out,"    native_array_record_%u[native_array_i].%s=(%s)sizeof(native_array_record_%u[native_array_i].%.*s);\n",
            k,row->field,row->lengthCName,k,(int)xl6ForeignPackParentLength(row->field),row->field);
    }
}
static int xl6IrCgenArrayProof(XL6_Output* out,const XL6_IrModule* m,const XL6_IrCallTarget* t)
{
    if(!xl6IrForeignArrayGroupsMatch(m,t))return 0;
    int recordHeader=0;
    for(size_t g=0;g<m->foreignArrayGroupCount;++g){const XL6_ForeignArrayGroupContract* group=&m->foreignArrayGroups[g];
        if(group->declaration!=t->declaration)continue;
        if(!recordHeader){xl6OutputPuts("#include <__xl_runtime/xl6_foreign_record_abi.h>\n",out);recordHeader=1;}
        if(group->recordCName[0])xl6OutputPrintf(out,
            "XLIR_NATIVE_ASSERT(XLIR_NATIVE_IS_TYPE((%s*)0,struct %s*), \"native Array tagged struct\");\n"
            "XLIR_NATIVE_ASSERT(XLIR_NATIVE_ALIGNOF(%s)<=XL6_FOREIGN_RECORD_ALIGNMENT_V1, \"native Array heap alignment\");\n"
            "#ifdef __cplusplus\nXLIR_NATIVE_ASSERT(std::is_trivial<%s>::value && std::is_standard_layout<%s>::value, \"native Array trivial record\");\n#endif\n",
            group->recordCName,group->recordCName,group->recordCName,group->recordCName,group->recordCName);
        if(group->sizeField[0])xl6OutputPrintf(out,
            "XLIR_NATIVE_ASSERT(XLIR_NATIVE_IS_TYPE(((%s*)0)->%s,%s), \"native Array sizeof field ABI\");\n"
            "XLIR_NATIVE_ASSERT(sizeof(%s)<=%s, \"native Array sizeof field range\");\n",
            group->recordCName,group->sizeField,group->sizeCName,group->recordCName,xl6IrCgenArrayLengthMax(group->sizeCName));
        if(group->recordCName[0])xl6IrCgenArrayRecordProof(out,m,t,group);
        if(!xl6IrCgenArrayPackProof(out,m,t,group))return 0;
        if(group->countAbi==XL6_FOREIGN_SPAN_COUNT_U64)xl6OutputPuts("XLIR_NATIVE_ASSERT(sizeof(size_t)<=sizeof(uint64_t), \"native Array uint64 count range\");\n",out);
        for(size_t c=0;c<group->arrayCount;++c){XL6_ForeignArrayInputContract col;const XL6_ForeignArrayFieldContract* field;
            if(!xl6IrForeignArrayColumn(m,group,c,&col,&field))return 0;
            if(field)xl6OutputPrintf(out,"XLIR_NATIVE_ASSERT(XLIR_NATIVE_IS_TYPE(((%s*)0)->%s,%s), \"native Array record field ABI\");\n",group->recordCName,field->field,col.elementCName);
            else xl6OutputPrintf(out,"XLIR_NATIVE_ASSERT(XLIR_NATIVE_IS_TYPE(*((%s)0),%s), \"native Array pointee ABI\");\n",
                col.pointerCName,col.elementCName);
            if(col.kind==XL6_FOREIGN_ARRAY_ELEMENT_SPAN)xl6OutputPrintf(out,
                "XLIR_NATIVE_ASSERT(XLIR_NATIVE_IS_TYPE(((%s*)0)->%s,%s), \"native Array span length ABI\");\n"
                "XLIR_NATIVE_ASSERT(sizeof(size_t)<=sizeof(uint64_t), \"native Array span length range\");\n",
                group->recordCName,field->lengthField,field->lengthCName);
            if(col.kind==XL6_FOREIGN_ARRAY_ELEMENT_VALUE && !xl6IrCgenPackPodProof(out,m,col.elementType,0))return 0;
            if(col.profile==XL6_FOREIGN_ARRAY_PROFILE_VALUE_SNAPSHOT)xl6OutputPrintf(out,
                "XLIR_NATIVE_ASSERT(XLIR_NATIVE_ALIGNOF(%s)<=XL6_FOREIGN_RECORD_ALIGNMENT_V1, \"native Array element heap alignment\");\n",col.elementCName);
            if(col.profile==XL6_FOREIGN_ARRAY_PROFILE_VIEW_CALL_PIN){const XL6_IrType* root=xl6IrForeignRootType(m,col.elementType);
                if(root->foreignScope)xl6OutputPrintf(out,"XLIR_NATIVE_ASSERT(XLIR_NATIVE_ALIGNOF(%s)<=XL6_FOREIGN_RECORD_ALIGNMENT_V1, \"native Array call pin alignment\");\n",root->foreignScope);}
        }
    }
    return !xl6OutputHasFailed(out);
}
static int xl6IrCgenArrayArguments(XL6_Output* out,const XL6_IrModule* m,const XL6_IrCallTarget* t,size_t physical)
{
    const XL6_ForeignArrayGroupContract* group=xl6IrForeignArrayGroupGet(m,t,physical);if(!group || group->packPhysicalIndexPlusOne)return 0;
    if(group->recordCName[0])xl6OutputPrintf(out,"native_array_record_%u",group->physicalIndex);
    else for(size_t c=0;c<group->arrayCount;++c){XL6_ForeignArrayInputContract col;
        if(!xl6IrForeignArrayColumn(m,group,c,&col,NULL))return 0;
        if(c)xl6OutputPuts(", ",out);
        xl6OutputPrintf(out,"(%s)native_array_data_%u_%lu",col.pointerCName,group->physicalIndex,(unsigned long)c);
    }
    xl6OutputPrintf(out,", (%s)native_array_count_%u",xl6ForeignSpanCountCName(group->countAbi),group->physicalIndex);
    return !xl6OutputHasFailed(out);
}
/* Divide a fixed per-call budget across groups. Select the storage type
 * before declaring the array: even one foreign record can exceed the
 * entire budget. The chosen array has the native type and alignment.
 * Other C implementations keep using the checked heap path. */
static void xl6IrCgenArrayRecordStorage(XL6_Output* out,const XL6_ForeignArrayGroupContract* group,
    unsigned groups)
{
    unsigned k=group->physicalIndex;
    const char* record=group->recordCName;
    unsigned bytes=64u/groups;
    xl6OutputPrintf(out,"    %s* native_array_record_%u=NULL; %s* native_array_heap_%u=NULL;\n",record,k,record,k);
    if(!bytes)return;
    xl6OutputPrintf(out,
        "#if defined(__cplusplus)\n"
        "    typedef typename std::conditional<(sizeof(%s)<=%u),%s,unsigned char>::type xlir_row_%u;\n"
        "#elif defined(__GNUC__) || defined(__TINYC__)\n"
        "    typedef __typeof__(*__builtin_choose_expr(sizeof(%s)<=%u,(%s*)0,(unsigned char*)0)) xlir_row_%u;\n"
        "#endif\n"
        "#if defined(__cplusplus) || defined(__GNUC__) || defined(__TINYC__)\n"
        "    xlir_row_%u native_array_local_%u[%u/sizeof(xlir_row_%u)];\n"
        "#endif\n",
        record,bytes,record,k,record,bytes,record,k,k,k,bytes,k);
}
static void xl6IrCgenArrayRecordPrepare(XL6_Output* out,const XL6_ForeignArrayGroupContract* group,
    unsigned groups,const char* errors)
{
    unsigned k=group->physicalIndex;
    xl6OutputPrintf(out,"    if(native_arrays_ok && native_array_count_%u) {\n",k);
    if(64u/groups)xl6OutputPrintf(out,
        "#if defined(__cplusplus) || defined(__GNUC__) || defined(__TINYC__)\n"
        "        if(native_array_count_%u<=sizeof(native_array_local_%u)/sizeof(*native_array_record_%u)) {\n"
        "            native_array_record_%u=(%s*)(void*)native_array_local_%u;\n"
        "            memset(native_array_record_%u,0,native_array_count_%u*sizeof(*native_array_record_%u));\n"
        "        } else\n"
        "#endif\n",k,k,k,k,group->recordCName,k,k,k,k);
    xl6OutputPrintf(out,
        "        if(native_array_count_%u>SIZE_MAX/sizeof(*native_array_record_%u)) xrtSetErrorKind(XERR_RANGE);\n"
        "        else native_array_record_%u=native_array_heap_%u=(%s*)xrtCalloc(native_array_count_%u,sizeof(*native_array_record_%u));\n"
        "        if(!native_array_record_%u) { native_arrays_ok=false; xl6ErrorScopeCaptureFailure(&%s); }\n"
        "    }\n",k,k,k,k,group->recordCName,k,k,k,errors);
}
static int xl6IrCgenArraysBegin(XL6_Output* out,const XL6_IrModule* m,const XL6_IrCallTarget* t,
    const XL6_IrValueId* values,const char* errors)
{
    int count=0;
    for(size_t g=0;g<m->foreignArrayGroupCount;++g)count+=m->foreignArrayGroups[g].declaration==t->declaration;
    if(!count)return 0;
    xl6OutputPrintf(out,"    { bool native_arrays_ok=!%s.failed;\n"
        "    if(xrtGetError()) { native_arrays_ok=false; xl6ErrorScopeCaptureFailure(&%s); }\n",errors,errors);
    /* Declare every cleanup carrier before any fallible preparation. */
    for(size_t g=0;g<m->foreignArrayGroupCount;++g){const XL6_ForeignArrayGroupContract* group=&m->foreignArrayGroups[g];
        if(group->declaration!=t->declaration)continue;
        unsigned k=group->physicalIndex;
        xl6OutputPrintf(out,"    size_t native_array_count_%u=0; int64_t native_array_size_%u=",k,k);
        xl6IrCgenForeignViewArgument(out,values,group->sizeParameter,NULL);xl6OutputPuts(";\n",out);
        if(group->recordCName[0])xl6IrCgenArrayRecordStorage(out,group,(unsigned)count);
        for(size_t c=0;c<group->arrayCount;++c){XL6_ForeignArrayInputContract col;
            if(!xl6IrForeignArrayColumn(m,group,c,&col,NULL))return -1;
            xl6OutputPrintf(out,"    XL6_SequenceReadPinV1 native_array_pin_%u_%lu={0};\n",k,(unsigned long)c);
            if(!group->recordCName[0])xl6OutputPrintf(out,"    %s* native_array_data_%u_%lu=NULL;\n",col.elementCName,k,(unsigned long)c);
            if(col.profile==XL6_FOREIGN_ARRAY_PROFILE_VIEW_CALL_PIN){const XL6_IrType* root=xl6IrForeignRootType(m,col.elementType);
                xl6OutputPrintf(out,"    typedef struct { XL6_ForeignView* owner; XL6_ForeignViewCallV1 call; ");
                if(root->foreignScope)xl6OutputPrintf(out,"%s scope; ",root->foreignScope);
                xl6OutputPrintf(out,"} xlir_array_views_%u_%lu; xlir_array_views_%u_%lu* native_array_views_%u_%lu=NULL;\n",k,(unsigned long)c,k,(unsigned long)c,k,(unsigned long)c);
            }
        }
    }
    /* Acquire stable backing before any Native scope/hook can reenter. */
    for(size_t g=0;g<m->foreignArrayGroupCount;++g){const XL6_ForeignArrayGroupContract* group=&m->foreignArrayGroups[g];
        if(group->declaration!=t->declaration)continue;
        unsigned k=group->physicalIndex;
        for(size_t c=0;c<group->arrayCount;++c){XL6_ForeignArrayInputContract col;xl6IrForeignArrayColumn(m,group,c,&col,NULL);
            const XL6_IrType* array=xl6IrTypeGet(&m->types,col.arrayType);const XL6_IrType* element=xl6IrTypeGet(&m->types,col.elementType);
            const char* descriptor=xl6IrCgenNativeSlotTypeExpr(array->sequenceLayout.slotAbi);if(!descriptor)return -1;
            xl6OutputPuts("    if(native_arrays_ok && !xl6SequenceReadPinBeginV1(",out);xl6IrCgenForeignViewArgument(out,values,group->firstParameter+c,NULL);
            xl6OutputPrintf(out,",0x%016llXULL,0x%016llXULL,%u,(%s)->Size,%s,&native_array_pin_%u_%lu)) { native_arrays_ok=false; xl6ErrorScopeCaptureFailure(&%s); }\n",
                (unsigned long long)array->typeValueId,(unsigned long long)element->typeValueId,(unsigned)array->sequenceLayout.transferAbi,descriptor,descriptor,k,(unsigned long)c,errors);
            if(!c)xl6OutputPrintf(out,"    native_array_count_%u=native_array_pin_%u_0.count;\n",k,k);
            else xl6OutputPrintf(out,"    if(native_arrays_ok && native_array_size_%u==-1 && native_array_pin_%u_%lu.count!=native_array_count_%u) { native_arrays_ok=false; xrtSetErrorKind(XERR_ARGUMENT); xl6ErrorScopeCaptureFailure(&%s); }\n"
                "    if(native_array_pin_%u_%lu.count<native_array_count_%u) native_array_count_%u=native_array_pin_%u_%lu.count;\n",k,k,(unsigned long)c,k,errors,k,(unsigned long)c,k,k,k,(unsigned long)c);
        }
        xl6OutputPrintf(out,"    if(native_arrays_ok && native_array_size_%u < -1) { native_arrays_ok=false; xrtSetErrorKind(XERR_RANGE); xl6ErrorScopeCaptureFailure(&%s); }\n"
            "    if(native_array_size_%u>=0 && (uint64_t)native_array_size_%u<native_array_count_%u) native_array_count_%u=(size_t)native_array_size_%u;\n",k,errors,k,k,k,k,k);
        if(group->countAbi==XL6_FOREIGN_SPAN_COUNT_INT)xl6OutputPrintf(out,"    if(native_arrays_ok && native_array_count_%u>INT_MAX) { native_arrays_ok=false; xrtSetErrorKind(XERR_RANGE); xl6ErrorScopeCaptureFailure(&%s); }\n",k,errors);
        if(group->recordCName[0])xl6IrCgenArrayRecordPrepare(out,group,(unsigned)count,errors);
        for(size_t c=0;c<group->arrayCount;++c){XL6_ForeignArrayInputContract col;xl6IrForeignArrayColumn(m,group,c,&col,NULL);
            if(!group->recordCName[0] && col.profile==XL6_FOREIGN_ARRAY_PROFILE_SCALAR_READ_PIN)
                xl6OutputPrintf(out,"    if(native_arrays_ok && native_array_count_%u) native_array_data_%u_%lu=(%s*)xrtTypedArrayConstData(native_array_pin_%u_%lu.storage);\n",k,k,(unsigned long)c,col.elementCName,k,(unsigned long)c);
            else if(!group->recordCName[0])xl6OutputPrintf(out,"    if(native_arrays_ok && native_array_count_%u) { if(native_array_count_%u>SIZE_MAX/sizeof(*native_array_data_%u_%lu)) xrtSetErrorKind(XERR_RANGE); else native_array_data_%u_%lu=(%s*)xrtCalloc(native_array_count_%u,sizeof(*native_array_data_%u_%lu)); if(!native_array_data_%u_%lu) { native_arrays_ok=false; xl6ErrorScopeCaptureFailure(&%s); } }\n",k,k,k,(unsigned long)c,k,(unsigned long)c,col.elementCName,k,k,(unsigned long)c,k,(unsigned long)c,errors);
            if(col.profile==XL6_FOREIGN_ARRAY_PROFILE_VIEW_CALL_PIN)xl6OutputPrintf(out,"    if(native_arrays_ok && native_array_count_%u) { if(native_array_count_%u>SIZE_MAX/sizeof(*native_array_views_%u_%lu)) xrtSetErrorKind(XERR_RANGE); else native_array_views_%u_%lu=(xlir_array_views_%u_%lu*)xrtCalloc(native_array_count_%u,sizeof(*native_array_views_%u_%lu)); if(!native_array_views_%u_%lu) { native_arrays_ok=false; xl6ErrorScopeCaptureFailure(&%s); } }\n",k,k,k,(unsigned long)c,k,(unsigned long)c,k,(unsigned long)c,k,k,(unsigned long)c,k,(unsigned long)c,errors);
        }
    }
    /* Snapshot pointer identities and materialize only non-identical layouts. */
    for(size_t g=0;g<m->foreignArrayGroupCount;++g){const XL6_ForeignArrayGroupContract* group=&m->foreignArrayGroups[g];
        if(group->declaration!=t->declaration)continue;
        unsigned k=group->physicalIndex;
        for(size_t c=0;c<group->arrayCount;++c){XL6_ForeignArrayInputContract col;const XL6_ForeignArrayFieldContract* field;xl6IrForeignArrayColumn(m,group,c,&col,&field);
            if(col.profile==XL6_FOREIGN_ARRAY_PROFILE_SCALAR_READ_PIN)continue;
            char destination[256];if(field)snprintf(destination,sizeof(destination),"native_array_record_%u[native_array_i].%s",k,field->field);
            else snprintf(destination,sizeof(destination),"native_array_data_%u_%lu[native_array_i]",k,(unsigned long)c);
            const XL6_IrType* element=xl6IrTypeGet(&m->types,col.elementType);
            xl6OutputPrintf(out,"    for(size_t native_array_i=0; native_arrays_ok && native_array_i<native_array_count_%u; ++native_array_i) { const void* native_array_slot=xl6SequenceReadPinSlotV1(&native_array_pin_%u_%lu,native_array_i); if(!native_array_slot) { native_arrays_ok=false; xl6ErrorScopeCaptureFailure(&%s); break; }\n",k,k,(unsigned long)c,errors);
            if(!c && field)xl6IrCgenArrayRecordSizes(out,m,t,group);
            if(col.kind==XL6_FOREIGN_ARRAY_ELEMENT_VIEW_RAW){
                xl6OutputPrintf(out,"    if(!xl6ForeignViewCopyValueV1(*(XL6_ForeignView* const*)native_array_slot,&native_array_views_%u_%lu[native_array_i].owner)) { native_arrays_ok=false; xl6ErrorScopeCaptureFailure(&%s); }\n",k,(unsigned long)c,errors);
                if(element->kind!=XL6_IR_TYPE_NULLABLE)xl6OutputPrintf(out,"    if(!native_array_views_%u_%lu[native_array_i].owner && native_arrays_ok) { native_arrays_ok=false; xrtSetErrorKind(XERR_TYPE); xl6ErrorScopeCaptureFailure(&%s); }\n",k,(unsigned long)c,errors);
            }else if(col.kind==XL6_FOREIGN_ARRAY_ELEMENT_SPAN){
                xl6OutputPuts("    { xbytesview native_array_slice={0}; ",out);
                if(col.profile==XL6_FOREIGN_ARRAY_PROFILE_BYTES_READ_PIN)xl6OutputPrintf(out,
                    "if(!*(xvalue* const*)native_array_slot || !xrtValueGetBytes(*(xvalue* const*)native_array_slot,&native_array_slice)) { native_arrays_ok=false; if(!xrtGetError())xrtSetErrorKind(XERR_TYPE); xl6ErrorScopeCaptureFailure(&%s); }\n",errors);
                else xl6OutputPuts("{ xstrview native_array_text=*(const xstrview*)native_array_slot; native_array_slice.Data=(const uint8_t*)native_array_text.Data; native_array_slice.Size=native_array_text.Size; }\n",out);
                xl6OutputPrintf(out,"    if(native_arrays_ok && native_array_slice.Size && !native_array_slice.Data) { native_arrays_ok=false; xrtSetErrorKind(XERR_ARGUMENT); xl6ErrorScopeCaptureFailure(&%s); }\n",errors);
                if(!strcmp(field->lengthCName,"int") || !strcmp(field->lengthCName,"uint32_t"))xl6OutputPrintf(out,
                    "    if(native_arrays_ok && native_array_slice.Size>%s) { native_arrays_ok=false; xrtSetErrorKind(XERR_RANGE); xl6ErrorScopeCaptureFailure(&%s); }\n",xl6IrCgenArrayLengthMax(field->lengthCName),errors);
                xl6OutputPrintf(out,"    if(native_arrays_ok) { %s=(%s)native_array_slice.Data; native_array_record_%u[native_array_i].%s=(%s)native_array_slice.Size; } }\n",destination,col.elementCName,k,field->lengthField,field->lengthCName);
            }else if(col.kind==XL6_FOREIGN_ARRAY_ELEMENT_C_STRING){
                xl6OutputPrintf(out,"    { xstrview native_array_text=*(const xstrview*)native_array_slot; if((native_array_text.Size && !native_array_text.Data) || (native_array_text.Data && memchr(native_array_text.Data,0,native_array_text.Size))%s) { native_arrays_ok=false; xrtSetErrorKind(XERR_ARGUMENT); xl6ErrorScopeCaptureFailure(&%s); } else %s=native_array_text.Data; }\n",element->kind==XL6_IR_TYPE_NULLABLE ? "":" || !native_array_text.Data",errors,destination);
            }else if(element->kind==XL6_IR_TYPE_C_RECORD){
                xl6OutputPrintf(out,"    { const xvalue* native_array_box=*(xvalue* const*)native_array_slot; xbytesview native_array_bytes={0}; if(!native_array_box || xrtValueTypeId(native_array_box)!=0x%016llXULL || !xrtValueGetBytes(native_array_box,&native_array_bytes) || native_array_bytes.Size!=sizeof(%s) || !native_array_bytes.Data) { native_arrays_ok=false; if(!xrtGetError()) xrtSetErrorKind(XERR_TYPE); xl6ErrorScopeCaptureFailure(&%s); } else memcpy(&%s,native_array_bytes.Data,sizeof(%s)); }\n",(unsigned long long)element->typeValueId,destination,errors,destination,destination);
            }else xl6OutputPrintf(out,"    memcpy(&%s,native_array_slot,sizeof(%s));\n",destination,destination);
            xl6OutputPuts("    }\n",out);
        }
    }
    xl6OutputPrintf(out,"    if(xrtGetError()) { xl6ErrorScopeCaptureFailure(&%s); }\n    if(%s.failed) native_arrays_ok=false;\n",errors,errors);
    /* Native call pins start only after every temporary and owner snapshot. */
    for(size_t g=0;g<m->foreignArrayGroupCount;++g){const XL6_ForeignArrayGroupContract* group=&m->foreignArrayGroups[g];if(group->declaration!=t->declaration)continue;unsigned k=group->physicalIndex;
        for(size_t c=0;c<group->arrayCount;++c){XL6_ForeignArrayInputContract col;const XL6_ForeignArrayFieldContract* field;xl6IrForeignArrayColumn(m,group,c,&col,&field);if(col.kind!=XL6_FOREIGN_ARRAY_ELEMENT_VIEW_RAW)continue;
            const XL6_IrType* root=xl6IrForeignRootType(m,col.elementType);
            xl6OutputPrintf(out,"    for(size_t native_array_i=0; native_arrays_ok && native_array_i<native_array_count_%u; ++native_array_i) { if(native_array_views_%u_%lu[native_array_i].owner) { if(!xl6ForeignViewCallBeginV1(native_array_views_%u_%lu[native_array_i].owner,&native_array_views_%u_%lu[native_array_i].call,",k,k,(unsigned long)c,k,(unsigned long)c,k,(unsigned long)c);
            if(root->foreignScope)xl6OutputPrintf(out,"&native_array_views_%u_%lu[native_array_i].scope,sizeof(native_array_views_%u_%lu[native_array_i].scope)",k,(unsigned long)c,k,(unsigned long)c);else xl6OutputPuts("NULL,0",out);
            xl6OutputPrintf(out,")) { native_arrays_ok=false; xl6ErrorScopeCaptureFailure(&%s); } }\n",errors);
            if(field)xl6OutputPrintf(out,"    native_array_record_%u[native_array_i].%s=",k,field->field);else xl6OutputPrintf(out,"    native_array_data_%u_%lu[native_array_i]=",k,(unsigned long)c);
            xl6OutputPrintf(out,"(%s)native_array_views_%u_%lu[native_array_i].call.raw;\n    if(xrtGetError()) { xl6ErrorScopeCaptureFailure(&%s); }\n    if(%s.failed) native_arrays_ok=false; }\n",col.elementCName,k,(unsigned long)c,errors,errors);
        }
    }
    xl6OutputPrintf(out,"    if(xrtGetError()) { xl6ErrorScopeCaptureFailure(&%s); }\n    if(%s.failed) native_arrays_ok=false;\n    if(native_arrays_ok) {\n",errors,errors);return count;
}
static void xl6IrCgenArraysEnd(XL6_Output* out,const XL6_IrModule* m,const XL6_IrCallTarget* t,const char* errors)
{
    xl6OutputPuts("    }\n",out);
    /* All backing pins remain alive through ordinary input ScopeEnd and every
     * projected element ScopeEnd/Drop, even when a cleanup hook reenters. */
    for(size_t g=m->foreignArrayGroupCount;g;--g){const XL6_ForeignArrayGroupContract* group=&m->foreignArrayGroups[g-1];if(group->declaration!=t->declaration)continue;unsigned k=group->physicalIndex;
        for(size_t c=group->arrayCount;c;--c){XL6_ForeignArrayInputContract col;xl6IrForeignArrayColumn(m,group,c-1,&col,NULL);
            if(col.kind==XL6_FOREIGN_ARRAY_ELEMENT_VIEW_RAW)xl6OutputPrintf(out,"    if(native_array_views_%u_%lu) { for(size_t native_array_i=native_array_count_%u;native_array_i;--native_array_i) { if(native_array_views_%u_%lu[native_array_i-1].call.self && !xl6ForeignViewCallEndV1(&native_array_views_%u_%lu[native_array_i-1].call)) xl6ErrorScopeCaptureFailure(&%s); if(native_array_views_%u_%lu[native_array_i-1].owner) { xl6ForeignViewDropValueV1(native_array_views_%u_%lu[native_array_i-1].owner); if(xrtGetError()) xl6ErrorScopeCaptureFailure(&%s); } } xrtFree(native_array_views_%u_%lu); }\n",k,(unsigned long)c-1,k,k,(unsigned long)c-1,k,(unsigned long)c-1,errors,k,(unsigned long)c-1,k,(unsigned long)c-1,errors,k,(unsigned long)c-1);
            if(!group->recordCName[0] && col.profile!=XL6_FOREIGN_ARRAY_PROFILE_SCALAR_READ_PIN)xl6OutputPrintf(out,"    xrtFree(native_array_data_%u_%lu);\n",k,(unsigned long)c-1);
        }
        if(group->recordCName[0])xl6OutputPrintf(out,"    xrtFree(native_array_heap_%u);\n",k);
    }
    for(size_t g=m->foreignArrayGroupCount;g;--g){const XL6_ForeignArrayGroupContract* group=&m->foreignArrayGroups[g-1];if(group->declaration!=t->declaration)continue;
        for(size_t c=group->arrayCount;c;--c)xl6OutputPrintf(out,"    if(native_array_pin_%u_%lu.self && !xl6SequenceReadPinEndV1(&native_array_pin_%u_%lu)) xl6ErrorScopeCaptureFailure(&%s);\n",group->physicalIndex,(unsigned long)c-1,group->physicalIndex,(unsigned long)c-1,errors);
    }
    xl6OutputPuts("    }\n",out);
}
