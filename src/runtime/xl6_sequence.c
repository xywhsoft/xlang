#include "src/runtime/xl6_sequence.h"
#include "src/runtime/xl6_scalar_domain_abi.h"
#include "src/runtime/xl6_ownership_scope.h"
#include "src/runtime/xl6_nullable_string.h"
#include "src/runtime/xl6_string_type.h"
#include "src/api/xl_foreign_error.h"
#include <limits.h>
#include <string.h>

static void mutationBegin(xrtownershipscope* scope)
{ if (!xrtOwnershipMutationBegin(scope)) abort(); }
static void mutationEnd(xrtownershipscope* scope)
{ if (!xrtOwnershipScopeEnd(scope)) abort(); }

/* xrtTypeValue copies dynamic COW shells. Language class/collection carriers
 * instead copy a reference, as fixed by the XLIR transfer ABI. Keep that
 * ownership distinction in one typed slot descriptor, never in a second
 * vector/allocator implementation or a false total-order comparator. */
static bool valueInit(ptr slot, const xrttype* type)
{ (void)type; *(xvalue**)slot = NULL; return true; }
static bool valueCopy(ptr target, const void* source, const xrttype* type)
{
    (void)type;
    xrtownershipscope mutation = {0}; mutationBegin(&mutation);
    xvalue* item = *(xvalue* const*)source;
    xvalue* copy = item ? xrtValueRetain(item) : NULL;
    if (item && !copy) { mutationEnd(&mutation); return false; }
    xvalue* prior = *(xvalue**)target; *(xvalue**)target = copy;
    mutationEnd(&mutation);
    xrtValueRelease(prior); return true;
}
static bool valueMove(ptr target, ptr source, const xrttype* type)
{
    (void)type;
    if (target == source) return true;
    xrtownershipscope mutation = {0}; mutationBegin(&mutation);
    xvalue* prior = *(xvalue**)target;
    *(xvalue**)target = *(xvalue**)source; *(xvalue**)source = NULL;
    mutationEnd(&mutation);
    xrtValueRelease(prior); return true;
}
static void valueDrop(ptr slot, const xrttype* type)
{
    (void)type;
    xrtownershipscope mutation = {0}; mutationBegin(&mutation);
    xvalue* prior = *(xvalue**)slot; *(xvalue**)slot = NULL;
    mutationEnd(&mutation); xrtValueRelease(prior);
}
static const xrttypeops referenceOps = {
    .Init=valueInit,.Copy=valueCopy,.Move=valueMove,.Drop=valueDrop,.Clone=valueCopy
};
static const xrttype referenceType = {
    /* FNV-1a of AbiName, identical to xrtTypeId(). */
    .Id=UINT64_C(0x3438DB3BD19344B4),.Kind=XRT_TYPE_HANDLE,
    .Flags=XRT_TYPE_FLAG_COPYABLE|XRT_TYPE_FLAG_REFERENCE|XRT_TYPE_FLAG_NULLABLE|
           XRT_TYPE_FLAG_FINAL|XRT_TYPE_FLAG_RELOCATABLE,
    .Name=XRT_STR_INIT("xlang-reference-slot"),.AbiName=XRT_STR_INIT("xl6.reference-slot.v1"),
    .Size=sizeof(xvalue*),.Align=_Alignof(xvalue*),.InstanceAlign=1,.Ops=&referenceOps
};

struct XL6_Sequence {
    volatile int32_t refs;
    xtypedarray* storage;
    uint64_t identity, elementIdentity;
    unsigned int transfer;
    size_t size;
    const xrttype* type;
    XL6_SequenceRoleV1 role;
    bool projectionBound;
    const xvalueconverter* projection;
    uint64_t resultArrayIdentity;
    XL6_SequenceAdmissionV3 admission;
    /* One-way release publication of the immutable admission capability.
     * Nested domain probes acquire this flag without pinning child storage. */
    xatomic32 admitted;
    xatomic32 busy;
    uint32_t readPins; /* Protected by the participating mutation transition. */
    const void* claim;
    xtypedarray* retired;
    bool cleared;
    XL6_SequenceIteratorStateV1 iterator;
};

static bool allocation(bool ok)
{
    if (!ok && !xrtGetError()) xrtSetErrorKind(XERR_MEMORY);
    return ok;
}
static void destroyStorage(xtypedarray* storage)
{
    xerror* saved = xrtTakeError();
    xrtTypedArrayDestroy(storage); xrtClearError(); xrtSetErrorTake(saved);
}
static void releaseOwner(XL6_Sequence* owner, bool endOperation)
{
    xrtownershipscope mutation = {0}; mutationBegin(&mutation);
    if (endOperation) {
        if (!xrtAtomic32Load(&owner->busy,XMEMORY_ACQUIRE)) abort();
        xrtAtomic32Store(&owner->busy,0,XMEMORY_RELEASE);
    }
    int32_t refs = xrtRefRelease(&owner->refs);
    if (refs < 0) abort();
    if (refs != 0) { mutationEnd(&mutation); return; }
    if (owner->retired || owner->readPins || xrtAtomic32Load(&owner->busy,XMEMORY_ACQUIRE)) abort();
    xerror* saved = xrtGetError() ? xrtTakeError() : NULL;
    /* Detach first: destruction may invoke language object/allocator hooks. */
    xtypedarray* storage = owner->storage; owner->storage = NULL;
    mutationEnd(&mutation);
    xrtTypedArrayDestroy(storage); xl6SequenceAdmissionDropV3(&owner->admission); xrtFree(owner);
    if (saved || xrtGetError()) {
        xrtClearError(); xrtSetErrorTake(saved);
    }
}
static void drop(void* opaque, void* user)
{
    (void)user;
    if (opaque) releaseOwner(opaque,false);
}
static bool retain(void* opaque, void** result, void* user)
{
    (void)user;
    XL6_Sequence* owner = opaque;
    xrtownershipscope mutation = {0}; mutationBegin(&mutation);
    bool ok = owner && result && !owner->cleared && xrtRefRetain(&owner->refs) > 0;
    if (ok) *result = owner;
    else xrtSetErrorKind(XERR_STATE);
    mutationEnd(&mutation); return ok;
}
static uint64 identityHash(ptr, ptr);
static bool identityEqual(ptr, ptr, ptr);
static const xvaluehandleops ops = {retain,drop,identityHash,identityEqual};
/* A destructor/allocator callback may release the caller's last handle.
 * Pin and publish BUSY in one participating transition. BUSY nodes REFUSE
 * graph inspection before any storage read, just like XRT's busy Value
 * backing; do not hold a mutation throughout native/user callback execution.
 * Reference slot descriptors separately protect every owning-edge transfer.
 * The atomic gate rejects concurrent/reentrant access, not a thread-safe
 * collection guarantee or automatic retry. */
static bool beginBodyMode(XL6_Sequence* owner,bool readOnly)
{
    uint32 expected = 0;
    if (owner->cleared || (owner->readPins && !readOnly) || !xrtAtomic32CompareExchange(&owner->busy,&expected,1,
            XMEMORY_ACQ_REL,XMEMORY_ACQUIRE)) {
        xrtSetErrorKind(XERR_STATE); return false;
    }
    if (xrtRefRetain(&owner->refs) <= 0) {
        xrtAtomic32Store(&owner->busy,0,XMEMORY_RELEASE);
        xrtSetErrorKind(XERR_STATE); return false;
    }
    return true;
}
static bool beginBody(XL6_Sequence* owner)
{return beginBodyMode(owner,false);}
void xl6SequenceEndV1(XL6_Sequence* owner)
{
    if (!owner) abort();
    /* Clear BUSY and return the operation's reference under one admission.
     * A final drop detaches storage before any allocator or element callback. */
    releaseOwner(owner,true);
}
XL6_SequenceIteratorStateV1* xl6SequenceIteratorStateV1(XL6_Sequence* owner)
{
    if (!owner || !xrtAtomic32Load(&owner->busy,XMEMORY_ACQUIRE)) abort();
    return &owner->iterator;
}
static bool pinned(const XL6_Sequence* owner)
{ return owner && xrtAtomic32Load(&owner->busy,XMEMORY_ACQUIRE) && !owner->cleared && owner->storage; }
const XL6_SequenceNativeValuePolicyV1* xl6SequenceNativeValuePolicyV1(const XL6_SequenceAdmissionV3* policy)
{
    if (!policy || policy->transfer!=XL6_SEQUENCE_TRANSFER_NATIVE_VALUE_V1 || !policy->data ||
        !policy->ops || !policy->ops->TraceSlot || !policy->boxedIdentity) return NULL;
    const XL6_SequenceNativeValuePolicyV1* value=policy->data;
    return value->type==policy->type && value->type && value->type->Size==policy->size &&
        value->content && value->content->Hash && value->content->Equal && value->Empty && value->Copy ? value : NULL;
}
static bool policyValid(const XL6_SequenceAdmissionV3* policy)
{
    return policy && ((!policy->ops && !policy->data && !policy->elementIdentity && !policy->transfer &&
        !policy->size && !policy->type && !policy->boxedIdentity && !policy->scalarDomain) || (policy->ops && policy->data && policy->elementIdentity &&
        policy->transfer>=1 && policy->transfer<=XL6_SEQUENCE_TRANSFER_NATIVE_VALUE_V1 && policy->size && policy->type &&
        ((policy->transfer==3)==(!policy->boxedIdentity)) &&
        (!policy->scalarDomain || (policy->transfer<3 && xl6ScalarDomainTagValidV1(policy->scalarDomain))) &&
        ((policy->transfer>=XL6_SEQUENCE_TRANSFER_FUTURE_REF_V1)==(policy->ops->TraceSlot!=NULL)) &&
        (policy->transfer!=XL6_SEQUENCE_TRANSFER_NATIVE_VALUE_V1 || xl6SequenceNativeValuePolicyV1(policy)) &&
        policy->ops->Retain && policy->ops->Drop && policy->ops->Slot && policy->ops->Value &&
        policy->ops->Equivalent && policy->ops->Defaultable));
}
void xl6SequenceAdmissionDropV3(XL6_SequenceAdmissionV3* policy)
{
    if (!policy || !policyValid(policy)) abort();
    XL6_SequenceAdmissionV3 saved=*policy; *policy=(XL6_SequenceAdmissionV3){0};
    if (saved.ops) {
        xerror* error=xrtTakeError(); saved.ops->Drop(saved.data);
        xrtClearError(); xrtSetErrorTake(error);
    }
}
bool xl6SequenceAdmissionCopyV3(XL6_Sequence* owner, XL6_SequenceAdmissionV3* target)
{
    if (!pinned(owner) || !target || !policyValid(target) || target->ops) { xrtSetErrorKind(XERR_ARGUMENT); return false; }
    if (owner->admission.ops && !owner->admission.ops->Retain(owner->admission.data)) return false;
    *target=owner->admission; return true;
}
bool xl6SequenceAcceptPhysicalSlotV1(const void* policy, const void* slot)
{
    (void)policy;
    return slot!=NULL;
}
bool xl6SequenceAdmissionTakeV3(XL6_Sequence* owner, XL6_SequenceAdmissionV3* source)
{
    if (!policyValid(source)) { xrtSetErrorKind(XERR_ARGUMENT); return false; }
    if (!pinned(owner) || owner->readPins || (owner->role!=XL6_SEQUENCE_ARRAY_V1 && owner->role!=XL6_SEQUENCE_STACK_V1 &&
        owner->role!=XL6_SEQUENCE_CURSOR_V1) ||
        owner->admission.ops || owner->admission.data || (source->ops &&
        (source->elementIdentity!=owner->elementIdentity || source->transfer!=owner->transfer ||
         source->size!=owner->size || source->type!=owner->type))) {
        xrtSetErrorKind(XERR_ARGUMENT); xl6SequenceAdmissionDropV3(source); return false;
    }
    /* The operation pin keeps the validated storage stable. Only policies
     * with an extra logical constraint need to inspect the individual slots. */
    if (source->ops) {
        size_t count=xrtTypedArrayCount(owner->storage);
        if (count && source->ops->Slot!=xl6SequenceAcceptPhysicalSlotV1) {
            const unsigned char* slots=xrtTypedArrayConstData(owner->storage);
            for (size_t i=0;i<count;++i)
                if (!slots || !source->ops->Slot(source->data,slots+i*owner->size)) {
                    xrtSetErrorKind(XERR_TYPE); xl6SequenceAdmissionDropV3(source); return false;
                }
        }
    }
    owner->admission=*source; *source=(XL6_SequenceAdmissionV3){0};
    if (owner->admission.ops) xrtAtomic32Store(&owner->admitted,1,XMEMORY_RELEASE);
    return true;
}
bool xl6SequenceAdmitSlotV1(XL6_Sequence* owner, const void* slot)
{
    if (!pinned(owner) || !slot) { xrtSetErrorKind(XERR_ARGUMENT); return false; }
    if (owner->admission.ops && !owner->admission.ops->Slot(owner->admission.data,slot)) {
        xrtSetErrorKind(XERR_TYPE); return false;
    }
    return true;
}
bool xl6SequenceAdmitValueV1(XL6_Sequence* owner, const xvalue* value)
{
    if (!pinned(owner) || !value) { xrtSetErrorKind(XERR_ARGUMENT); return false; }
    if (owner->admission.ops && !owner->admission.ops->Value(owner->admission.data,value)) {
        xrtSetErrorKind(XERR_TYPE); return false;
    }
    return true;
}
bool xl6SequenceAdmissionEquivalentV1(XL6_Sequence* left, XL6_Sequence* right)
{
    if (!pinned(left) || !pinned(right)) { xrtSetErrorKind(XERR_ARGUMENT); return false; }
    if (left->admission.ops!=right->admission.ops ||
        left->admission.boxedIdentity!=right->admission.boxedIdentity ||
        left->admission.scalarDomain!=right->admission.scalarDomain ||
        (left->admission.ops && !left->admission.ops->Equivalent(left->admission.data,right->admission.data))) {
        xrtSetErrorKind(XERR_TYPE); return false;
    }
    return true;
}
uint64_t xl6SequenceBoxedIdentityV1(XL6_Sequence* owner)
{
    if (!pinned(owner)) abort();
    return owner->admission.boxedIdentity;
}
uint32_t xl6SequenceScalarDomainV1(XL6_Sequence* owner)
{if(!pinned(owner))abort();return owner->admission.scalarDomain;}
bool xl6SequenceAdmissionDefaultableV1(XL6_Sequence* owner)
{
    if (!pinned(owner)) { xrtSetErrorKind(XERR_ARGUMENT); return false; }
    if (owner->admission.ops && !owner->admission.ops->Defaultable(owner->admission.data)) {
        xrtSetErrorKind(XERR_TYPE); return false;
    }
    return true;
}
static bool initDefault(ptr slot,const xrttype* type,ptr context)
{
    const XL6_SequenceAdmissionV3* policy=context;
    if (!policy->ops->InitDefault(policy->data,slot)) return false;
    if (policy->ops->Slot(policy->data,slot)) return true;
    xrtSetErrorKind(XERR_TYPE);
    xerror* error=xrtTakeError(); xrtTypeDropValue(type,slot);
    xrtClearError(); xrtSetErrorTake(error); return false;
}
bool xl6SequenceResizeStorageV1(XL6_Sequence* owner,size_t count)
{
    if (!pinned(owner) || owner->readPins) { xrtSetErrorKind(XERR_STATE); return false; }
    if (count>xrtTypedArrayCount(owner->storage) && !xl6SequenceAdmissionDefaultableV1(owner)) return false;
    const XL6_SequenceAdmissionV3* policy=&owner->admission;
    return xrtTypedArrayResizeWithInitializer(owner->storage,count,
        policy->ops && policy->ops->InitDefault ? initDefault : NULL,(ptr)policy);
}
bool xl6SequenceExtractTailV1(XL6_Sequence* source, XL6_Sequence* target,
    size_t depth, size_t maximum, bool take)
{
    if (!pinned(source) || !pinned(target) || target->readPins || (take && source->readPins) || source==target ||
        (source->role!=XL6_SEQUENCE_ARRAY_V1 && source->role!=XL6_SEQUENCE_STACK_V1) ||
        target->role!=XL6_SEQUENCE_ARRAY_V1 || source->iterator.prepared || target->iterator.prepared ||
        source->elementIdentity!=target->elementIdentity || source->transfer!=target->transfer ||
        source->size!=target->size || source->type!=target->type ||
        xrtTypedArrayCount(target->storage)!=0 || (take && depth)) {
        xrtSetErrorKind(XERR_ARGUMENT); return false;
    }
    size_t count=xrtTypedArrayCount(source->storage);
    if (depth>count) { xrtSetErrorKind(XERR_RANGE); return false; }
    size_t available=count-depth, selected=maximum<available ? maximum : available;
    /* Stack's native payload contract does not by itself prove an Array's
     * logical domain. Check every selected slot against the final target's
     * resident policy before copying or moving anything. */
    for (size_t i=0;i<selected;++i)
        if (!xl6SequenceAdmitSlotV1(target,xrtTypedArrayConstGet(source->storage,count-depth-1-i)))
            return false;
    xtypedarray* prepared=take ? xrtTypedArrayTakeTail(source->storage,selected,true) :
        xrtTypedArraySlice(source->storage,available-selected,selected,true);
    if (!prepared) { allocation(false); return false; }
    /* TakeTail has already committed the source. The remaining publication
     * must not allocate, bind identities, retain metadata or run element
     * callbacks. Both BUSY owner pins protect the graph until this swap. */
    xrtownershipscope mutation={0}; mutationBegin(&mutation);
    xtypedarray* previous=target->storage; target->storage=prepared;
    mutationEnd(&mutation);
    /* The detached target storage was empty: no element destructor runs here.
     * Preserve the operation's pending diagnostic during allocator cleanup. */
    destroyStorage(previous); return true;
}
bool xl6SequenceTupleV1(uint64_t identity, uint64_t elementIdentity, unsigned int transfer,
                  size_t size, const xrttype* type)
{
    if (!identity || !elementIdentity || !size || !type || type->Size != size ||
        transfer < 1 || transfer > XL6_SEQUENCE_TRANSFER_NATIVE_VALUE_V1 || !xrtTypeIsCopyable(type) ||
        (transfer == 1 && (type->Flags & (XRT_TYPE_FLAG_TRIVIAL_COPY|XRT_TYPE_FLAG_TRIVIAL_DROP)) !=
                          (XRT_TYPE_FLAG_TRIVIAL_COPY|XRT_TYPE_FLAG_TRIVIAL_DROP)) ||
        (transfer == 2 && type != xrtTypeStringView() && !xl6NullableStringTypeAbiV1(type) &&
                         !xl6StringTypeAbiV1(type)) ||
        (transfer == 3 && type != xrtTypeValue()) ||
        (transfer == XL6_SEQUENCE_TRANSFER_FUTURE_REF_V1 &&
         (type->Kind != XRT_TYPE_FUTURE || size != sizeof(xfuture*) ||
          !(type->Flags & XRT_TYPE_FLAG_REFERENCE))) ||
        (transfer == XL6_SEQUENCE_TRANSFER_NATIVE_VALUE_V1 &&
         ((type->Kind!=XRT_TYPE_RECORD &&
           !(type->Kind==XRT_TYPE_OPTIONAL && (type->Flags&XRT_TYPE_FLAG_NULLABLE))) ||
          (type->Flags & (XRT_TYPE_FLAG_REFERENCE|XRT_TYPE_FLAG_TRIVIAL_DROP))))) {
        xrtSetErrorKind(XERR_ARGUMENT); return false;
    }
    return true;
}
static bool admitsRole(const xvalue* value,XL6_SequenceRoleV1 role,uint64_t identity,
    uint64_t element,unsigned int transfer,size_t size,const xrttype* type)
{
    if (!identity || !value || xrtValueType(value)!=XVALUE_HANDLE || xrtValueTypeId(value)!=identity)
        return false;
    /* Participating mutation excludes graph freeze/clear. The role/identity
     * are immutable; the acquired publication flag is the only policy fact
     * read. Do not access storage, projection or callbacks, or reject BUSY:
     * a legal nested value graph can point back to an already-pinned owner. */
    xrtownershipscope mutation={0}; mutationBegin(&mutation);
    void* raw=NULL; void* user=NULL; const xvaluehandleops* actual=NULL;
    bool result=false;
    if (xrtValueGetHandle(value,&raw,&actual,&user) && actual==&ops && raw && !user) {
        const XL6_Sequence* owner=raw;
        result=owner->role==role && owner->identity==identity &&
            (!element || (owner->elementIdentity==element && owner->transfer==transfer &&
                owner->size==size && owner->type==type)) &&
            xrtAtomic32Load(&owner->admitted,XMEMORY_ACQUIRE)==1 && !owner->cleared;
    }
    mutationEnd(&mutation); return result;
}
bool xl6SequenceAdmitsArrayV1(const xvalue* value,uint64_t identity)
{ return admitsRole(value,XL6_SEQUENCE_ARRAY_V1,identity,0,0,0,NULL); }
bool xl6SequenceAdmitsRoleV1(const xvalue* value,XL6_SequenceRoleV1 role,uint64_t identity,
    uint64_t element,unsigned int transfer,size_t size,const xrttype* type)
{
    return (role==XL6_SEQUENCE_ARRAY_V1 || role==XL6_SEQUENCE_STACK_V1) && element &&
        transfer>=1 && transfer<=XL6_SEQUENCE_TRANSFER_NATIVE_VALUE_V1 && size && type &&
        admitsRole(value,role,identity,element,transfer,size,type);
}
static bool samePolicy(const XL6_SequenceAdmissionV3* left,const XL6_SequenceAdmissionV3* right)
{
    return left->ops && left->ops==right->ops &&
        left->elementIdentity==right->elementIdentity && left->transfer==right->transfer &&
        left->size==right->size && left->type==right->type &&
        left->boxedIdentity==right->boxedIdentity &&
        left->scalarDomain==right->scalarDomain &&
        (left->data==right->data || left->ops->Equivalent(left->data,right->data));
}
bool xl6SequenceSchemaCopyV1(const xvalue* value,XL6_SequenceRoleV1* role,
    XL6_SequenceLayoutV1* layout,XL6_SequenceAdmissionV3* target)
{
    if (!value || !role || !layout || !target || !policyValid(target) || target->ops) {
        xrtSetErrorKind(XERR_ARGUMENT); return false;
    }
    xrtownershipscope mutation={0}; mutationBegin(&mutation);
    void* raw=NULL; void* user=NULL; const xvaluehandleops* actual=NULL;
    bool ok=false;
    if (xrtValueGetHandle(value,&raw,&actual,&user) && actual==&ops && raw && !user) {
        const XL6_Sequence* owner=raw;
        if (owner->cleared || xrtValueTypeId(value)!=owner->identity ||
            (owner->role!=XL6_SEQUENCE_ARRAY_V1 && owner->role!=XL6_SEQUENCE_STACK_V1) ||
            xrtAtomic32Load(&owner->admitted,XMEMORY_ACQUIRE)!=1) xrtSetErrorKind(XERR_STATE);
        else if (owner->admission.ops->Retain(owner->admission.data)) {
            *target=owner->admission;
            *role=owner->role;
            *layout=(XL6_SequenceLayoutV1){owner->identity,owner->elementIdentity,
                owner->transfer,owner->size,owner->type};
            ok=true;
        }
    } else xrtSetErrorKind(XERR_ARGUMENT);
    mutationEnd(&mutation); return ok;
}
bool xl6SequenceAdmitsSchemaV1(const xvalue* value,XL6_SequenceRoleV1 role,
    const XL6_SequenceLayoutV1* layout,const XL6_SequenceAdmissionV3* expected)
{
    if (!layout || !expected || !expected->ops || !expected->data || !value ||
        (role!=XL6_SEQUENCE_ARRAY_V1 && role!=XL6_SEQUENCE_STACK_V1) ||
        xrtValueType(value)!=XVALUE_HANDLE || xrtValueTypeId(value)!=layout->identity) return false;
    xrtownershipscope mutation={0}; mutationBegin(&mutation);
    void* raw=NULL; void* user=NULL; const xvaluehandleops* actual=NULL;
    bool result=false;
    if (xrtValueGetHandle(value,&raw,&actual,&user) && actual==&ops && raw && !user) {
        const XL6_Sequence* owner=raw;
        result=owner->role==role && owner->identity==layout->identity &&
            owner->elementIdentity==layout->elementIdentity && owner->transfer==layout->transfer &&
            owner->size==layout->size && owner->type==layout->type &&
            xrtAtomic32Load(&owner->admitted,XMEMORY_ACQUIRE)==1 && !owner->cleared &&
            samePolicy(&owner->admission,expected);
    }
    mutationEnd(&mutation); return result;
}
static XL6_Sequence* borrow(const xvalue* value, uint64_t identity, uint64_t elementIdentity,
                         unsigned int transfer, size_t size, const xrttype* type)
{
    if (!value || xrtValueType(value) == XVALUE_NULL) {
        xrtSetErrorKind(XERR_ARGUMENT); return NULL;
    }
    void* raw = NULL; const xvaluehandleops* actual = NULL;
    if (!xl6SequenceTupleV1(identity,elementIdentity,transfer,size,type) ||
        xrtValueTypeId(value) != identity || !xrtValueGetHandle(value,&raw,&actual,NULL) ||
        actual != &ops || !raw) { xrtSetErrorKind(XERR_ARGUMENT); return NULL; }
    XL6_Sequence* owner = raw;
    if (owner->cleared) { xrtSetErrorKind(XERR_STATE); return NULL; }
    if (owner->identity != identity || owner->elementIdentity != elementIdentity ||
        owner->transfer != transfer || owner->size != size || owner->type != type || !owner->storage) {
        xrtSetErrorKind(XERR_ARGUMENT); return NULL;
    }
    return owner;
}
static XL6_Sequence* beginAsMode(const xvalue* value, uint64_t identity, uint64_t elementIdentity,
    unsigned int transfer, size_t size, const xrttype* type, bool iterator,bool readOnly)
{
    xrtownershipscope mutation = {0}; mutationBegin(&mutation);
    XL6_Sequence* owner = borrow(value,identity,elementIdentity,transfer,size,type);
    if (owner && (owner->iterator.prepared != iterator ||
        (iterator && owner->role!=XL6_SEQUENCE_CURSOR_V1))) { xrtSetErrorKind(XERR_ARGUMENT); owner=NULL; }
    if (owner && !beginBodyMode(owner,readOnly)) owner = NULL;
    mutationEnd(&mutation); return owner;
}
static XL6_Sequence* beginAs(const xvalue* value,uint64_t identity,uint64_t elementIdentity,
    unsigned int transfer,size_t size,const xrttype* type,bool iterator)
{return beginAsMode(value,identity,elementIdentity,transfer,size,type,iterator,false);}
XL6_Sequence* xl6SequenceBeginReadRoleV1(const xvalue* value,XL6_SequenceRoleV1 role,uint64_t identity,
    uint64_t elementIdentity,unsigned int transfer,size_t size,const xrttype* type)
{
    XL6_Sequence* owner=beginAsMode(value,identity,elementIdentity,transfer,size,type,false,true);
    if(owner && owner->role!=role){xl6SequenceEndV1(owner);xrtSetErrorKind(XERR_TYPE);return NULL;}
    return owner;
}
XL6_Sequence* xl6SequenceBeginV1(const xvalue* value, uint64_t identity, uint64_t elementIdentity,
                        unsigned int transfer, size_t size, const xrttype* type)
{ return beginAsMode(value,identity,elementIdentity,transfer,size,type,false,false); }
XL6_Sequence* xl6SequenceBeginRoleV1(const xvalue* value, XL6_SequenceRoleV1 role,
    uint64_t identity, uint64_t elementIdentity, unsigned int transfer, size_t size, const xrttype* type)
{
    XL6_Sequence* owner=beginAs(value,identity,elementIdentity,transfer,size,type,false);
    if (owner && owner->role!=role) {
        xl6SequenceEndV1(owner); xrtSetErrorKind(XERR_ARGUMENT); return NULL;
    }
    return owner;
}
bool xl6SequenceBindProjectionRoleV1(XL6_Sequence* owner, XL6_SequenceRoleV1 role,
    const xvalueconverter* converter)
{
    if ((role!=XL6_SEQUENCE_ARRAY_V1 && role!=XL6_SEQUENCE_STACK_V1) ||
        !owner || !xrtAtomic32Load(&owner->busy,XMEMORY_ACQUIRE) ||
        owner->role!=role || owner->cleared ||
        (converter && (converter->Context || !converter->ToTyped || !converter->FromTyped)) ||
        (owner->projectionBound && owner->projection!=converter)) {
        xrtSetErrorKind(XERR_ARGUMENT); return false;
    }
    owner->projection=converter; owner->projectionBound=true; return true;
}
bool xl6SequenceBindProjectionV1(XL6_Sequence* owner, const xvalueconverter* converter)
{ return xl6SequenceBindProjectionRoleV1(owner,XL6_SEQUENCE_ARRAY_V1,converter); }
bool xl6SequenceBindStackResultArrayV1(XL6_Sequence* owner,uint64_t identity)
{
    if (!owner || owner->role!=XL6_SEQUENCE_STACK_V1 || !identity ||
        !xrtAtomic32Load(&owner->busy,XMEMORY_ACQUIRE) || !owner->projectionBound || owner->cleared ||
        (owner->resultArrayIdentity && owner->resultArrayIdentity!=identity)) {
        xrtSetErrorKind(XERR_ARGUMENT); return false;
    }
    owner->resultArrayIdentity=identity; return true;
}
uint64_t xl6SequenceStackResultArrayV1(XL6_Sequence* owner)
{
    if (!owner || owner->role!=XL6_SEQUENCE_STACK_V1 ||
        !xrtAtomic32Load(&owner->busy,XMEMORY_ACQUIRE) || owner->cleared || !owner->resultArrayIdentity) {
        xrtSetErrorKind(XERR_STATE); return 0;
    }
    return owner->resultArrayIdentity;
}
static int beginErasedRole(const xvalue* value, XL6_SequenceRoleV1 role, XL6_Sequence** result,
    XL6_SequenceLayoutV1* layout, const xvalueconverter** converter,bool readOnly)
{
    if (!result || !layout || !converter) { xrtSetErrorKind(XERR_ARGUMENT); return -1; }
    *result=NULL; *layout=(XL6_SequenceLayoutV1){0}; *converter=NULL;
    if (role!=XL6_SEQUENCE_ARRAY_V1 && role!=XL6_SEQUENCE_STACK_V1) {
        xrtSetErrorKind(XERR_ARGUMENT); return -1;
    }
    /* No foreign pointer is dereferenced before the sealed handle ops match. */
    xrtownershipscope mutation={0}; mutationBegin(&mutation);
    if (!value || xrtValueType(value)!=XVALUE_HANDLE) { mutationEnd(&mutation); return 0; }
    void* raw=NULL; const xvaluehandleops* actual=NULL;
    if (!xrtValueGetHandle(value,&raw,&actual,NULL)) { mutationEnd(&mutation); return -1; }
    if (actual!=&ops || !raw) { mutationEnd(&mutation); return 0; }
    XL6_Sequence* owner=raw; int status=0; bool unbound=false;
    if (owner->role==role) {
        status=-1;
        if (owner->cleared || !owner->storage ||
            xrtValueTypeId(value)!=owner->identity) xrtSetErrorKind(XERR_STATE);
        else if (beginBodyMode(owner,readOnly)) {
            /* Read the policy only AFTER acquiring BUSY. Binding publishes it
             * through End's release; a concurrent binder must not race with
             * an early read of projectionBound/projection. */
            if (!owner->projectionBound) unbound=true;
            else {
                *layout=(XL6_SequenceLayoutV1){owner->identity,owner->elementIdentity,
                    owner->transfer,owner->size,owner->type};
                *converter=owner->projection; *result=owner; status=1;
            }
        }
    }
    mutationEnd(&mutation);
    if (unbound) { xl6SequenceEndV1(owner); xrtSetErrorKind(XERR_STATE); }
    return status;
}
int xl6SequenceBeginErasedRoleV1(const xvalue* value,XL6_SequenceRoleV1 role,XL6_Sequence** result,
    XL6_SequenceLayoutV1* layout,const xvalueconverter** converter)
{return beginErasedRole(value,role,result,layout,converter,false);}
int xl6SequenceBeginErasedReadRoleV1(const xvalue* value,XL6_SequenceRoleV1 role,XL6_Sequence** result,
    XL6_SequenceLayoutV1* layout,const xvalueconverter** converter)
{return beginErasedRole(value,role,result,layout,converter,true);}
int xl6SequenceBeginErasedArrayV1(const xvalue* value, XL6_Sequence** result,
    XL6_SequenceLayoutV1* layout, const xvalueconverter** converter)
{ return xl6SequenceBeginErasedRoleV1(value,XL6_SEQUENCE_ARRAY_V1,result,layout,converter); }
int xl6SequenceGraphBeginV1(const xvaluehandleops* actual, ptr raw, ptr user,
    uint64_t identity, XL6_Sequence** result, XL6_SequenceLayoutV1* layout,
    const xvalueconverter** converter)
{
    if (!result || !layout || !converter) { xrtSetErrorKind(XERR_ARGUMENT); return -1; }
    if (actual!=&ops) return 0;
    if (!raw || user) { xrtSetErrorKind(XERR_STATE); return -1; }
    xrtownershipscope mutation={0}; mutationBegin(&mutation);
    XL6_Sequence* owner=raw; int status=0; bool rejected=false;
    if (owner->role==XL6_SEQUENCE_ARRAY_V1) {
        status=-1;
        if (owner->cleared || !owner->storage || identity!=owner->identity)
            xrtSetErrorKind(XERR_STATE);
        else if (beginBody(owner)) {
            if (!owner->projectionBound || !owner->admission.ops ||
                xrtAtomic32Load(&owner->admitted,XMEMORY_ACQUIRE)!=1) rejected=true;
            else {
                *layout=(XL6_SequenceLayoutV1){owner->identity,owner->elementIdentity,
                    owner->transfer,owner->size,owner->type};
                *converter=owner->projection; *result=owner; status=1;
            }
        }
    }
    mutationEnd(&mutation);
    if (rejected) { xl6SequenceEndV1(owner); xrtSetErrorKind(XERR_STATE); }
    return status;
}
XL6_Sequence* xl6SequenceIteratorBeginV1(const xvalue* value, uint64_t identity, uint64_t elementIdentity,
                        unsigned int transfer, size_t size, const xrttype* type)
{ return beginAs(value,identity,elementIdentity,transfer,size,type,true); }

/* Physical graph: each Value shell owns ONE wrapper, and the wrapper owns
 * each native reference slot once (including duplicates). Never flatten the
 * shell directly to elements: two shells can share this counted wrapper. */
static bool ownershipCount(const void* data, size_t* count)
{
    const XL6_Sequence* owner = data;
    if (!owner || !count || owner->refs <= 0 || owner->cleared || owner->readPins ||
        xrtAtomic32Load(&owner->busy,XMEMORY_ACQUIRE)) return false;
    *count = (size_t)owner->refs; return true;
}
static bool ownershipTrace(const void* data, xrtownershipvisitor visit, void* context)
{
    const XL6_Sequence* owner = data; size_t refs;
    if (!visit || !ownershipCount(data,&refs) || !owner->storage) return false;
    if (owner->transfer < 3) return true;
    /* A native reference cannot be frozen without its owned resident graph
     * policy. Refuse unprofiled storage instead of hiding owning children. */
    if (owner->transfer>=XL6_SEQUENCE_TRANSFER_FUTURE_REF_V1 &&
        (!owner->admission.ops || !owner->admission.ops->TraceSlot)) return false;
    size_t count = xrtTypedArrayCount(owner->storage);
    for (size_t depth = 0; depth < count; ++depth) {
        const void* slot=xrtTypedArrayConstGet(owner->storage,count-depth-1u);
        if (owner->transfer>=XL6_SEQUENCE_TRANSFER_FUTURE_REF_V1) {
            if (!owner->admission.ops->TraceSlot(owner->admission.data,slot,visit,context)) return false;
        } else {
            const xvalue* item=*(xvalue* const*)slot;
            if (!visit(xrtValueOwnership(item),context)) return false;
        }
    }
    return true;
}
static const xrtownershipops ownershipOps = {ownershipCount,ownershipTrace};
static bool handleTrace(const xvalue* value, xrtownershipvisitor visit, void* context)
{
    void* raw = NULL; const xvaluehandleops* actual = NULL; void* user = NULL;
    return visit && xrtValueGetHandle(value,&raw,&actual,&user) && actual == &ops && !user && raw &&
        visit((xrtownershipref){raw,&ownershipOps},context);
}
static bool ownershipHold(const void* data)
{
    XL6_Sequence* owner = (XL6_Sequence*)data;
    return owner->refs > 0 && owner->refs < INT32_MAX && xrtRefRetain(&owner->refs) > 0;
}
static void ownershipDrop(const void* data) { drop((void*)data,NULL); }
static bool ownershipClaim(const void* data, const void* token)
{
    XL6_Sequence* owner = (XL6_Sequence*)data;
    if (!token || owner->cleared || (owner->claim && owner->claim != token)) return false;
    owner->claim = token; return true;
}
static void ownershipRestore(const void* data, const void* token)
{
    XL6_Sequence* owner = (XL6_Sequence*)data;
    if (!token || owner->claim != token || owner->cleared) abort();
    owner->claim = NULL;
}
static void ownershipClear(const void* data, const void* token)
{
    XL6_Sequence* owner = (XL6_Sequence*)data;
    if (!token || owner->claim != token || owner->cleared || owner->retired ||
        xrtAtomic32Load(&owner->busy,XMEMORY_ACQUIRE)) abort();
    /* Freeze phase is infallible: no allocation, element drop or user code. */
    owner->retired = owner->storage; owner->storage = NULL; owner->cleared = true;
}
static bool ownershipFinish(const void* data, const void* token)
{
    XL6_Sequence* owner = (XL6_Sequence*)data;
    xrtownershipscope mutation = {0}; mutationBegin(&mutation);
    if (!token || owner->claim != token || !owner->cleared) abort();
    xtypedarray* retired = owner->retired; owner->retired = NULL;
    mutationEnd(&mutation); destroyStorage(retired); return true;
}
const xrtownershipadapterv1* xl6SequenceOwnershipAdapterV2(xrtownershipref ref,
    const XL6_SequenceAdmissionOpsV2* const* policies,size_t count)
{
    static const xrtownershipadapterv1 adapter = {sizeof(adapter),ownershipHold,ownershipDrop,
        ownershipClaim,ownershipRestore,NULL,ownershipClear,ownershipFinish};
    size_t refs;
    if (count && !policies) return NULL;
    if (ref.Data && ref.Ops == &ownershipOps) {
        const XL6_Sequence* owner=ref.Data;
        if (owner->transfer>=XL6_SEQUENCE_TRANSFER_FUTURE_REF_V1) {
            bool admitted=false;
            for (size_t i=0;i<count;++i)
                if (policies[i] && policies[i]==owner->admission.ops) { admitted=true; break; }
            if (!admitted) return NULL;
        }
        return ownershipCount(ref.Data,&refs) ? &adapter : NULL;
    }
    return xrtValueHandleOwnershipAdapterV1(ref,&ops,handleTrace);
}
const xrtownershipadapterv1* xl6SequenceOwnershipAdapterV1(xrtownershipref ref)
{ return xl6SequenceOwnershipAdapterV2(ref,NULL,0); }
xvalue* xl6SequenceWrapAsV1(xtypedarray* storage, XL6_SequenceRoleV1 role, uint64_t identity, uint64_t elementIdentity,
                    unsigned int transfer, size_t size, const xrttype* type)
{
    if (!storage) { allocation(false); return NULL; }
    if ((role!=XL6_SEQUENCE_ARRAY_V1 && role!=XL6_SEQUENCE_STACK_V1 && role!=XL6_SEQUENCE_CURSOR_V1) ||
        !xl6SequenceTupleV1(identity,elementIdentity,transfer,size,type)) {
        if (!xrtGetError()) xrtSetErrorKind(XERR_ARGUMENT);
        destroyStorage(storage); return NULL;
    }
    if (xrtTypedArrayItemType(storage) != xl6SequenceStorageTypeV1(transfer,type)) {
        xrtSetErrorKind(XERR_ARGUMENT); destroyStorage(storage); return NULL;
    }
    XL6_Sequence* owner = xrtMalloc(sizeof(*owner));
    if (!owner) { allocation(false); destroyStorage(storage); return NULL; }
    *owner = (XL6_Sequence){.refs=1,.storage=storage,.identity=identity,
        .elementIdentity=elementIdentity,.transfer=transfer,.size=size,.type=type,.role=role};
    xrtAtomic32Init(&owner->busy,0);
    xrtAtomic32Init(&owner->admitted,0);
    xvalue* result = xrtValueHandleTake((void**)&owner,&ops,NULL);
    if (!result) { allocation(false); drop(owner,NULL); return NULL; }
    if (!xrtValueHandleOwnershipBindPhased(result,handleTrace) || !xrtValueTypeIdBind(result,identity)) {
        xerror* failure = xrtTakeError(); xrtValueRelease(result);
        xrtClearError(); xrtSetErrorTake(failure); return NULL;
    }
    return result;
}
xvalue* xl6SequenceWrapV1(xtypedarray* storage, uint64_t identity, uint64_t elementIdentity,
    unsigned int transfer, size_t size, const xrttype* type)
{ return xl6SequenceWrapAsV1(storage,XL6_SEQUENCE_ARRAY_V1,identity,elementIdentity,transfer,size,type); }
/* Internal callers own a validated policy (empty is allowed for low-level
 * clones). Wrap consumes storage; Take consumes metadata. Rollback must not
 * replace the first failure with an error from a destructor. */
static xvalue* wrapAdmitted(xtypedarray* storage, XL6_SequenceRoleV1 role, uint64_t identity,
    uint64_t element, unsigned int transfer, size_t size, const xrttype* type,
    XL6_SequenceAdmissionV3* admission)
{
    xvalue* result=xl6SequenceWrapAsV1(storage,role,identity,element,transfer,size,type);
    if (result) {
        XL6_Sequence* owner=xl6SequenceBeginRoleV1(result,role,identity,element,transfer,size,type);
        if (!owner || !xl6SequenceAdmissionTakeV3(owner,admission)) {
            if (owner) xl6SequenceEndV1(owner);
            xerror* failure=xrtTakeError(); xrtValueRelease(result); result=NULL;
            xrtClearError(); xrtSetErrorTake(failure);
        } else xl6SequenceEndV1(owner);
    }
    xl6SequenceAdmissionDropV3(admission); return result;
}
xvalue* xl6SequenceCreateAdmittedV1(XL6_SequenceRoleV1 role, uint64_t identity,
    XL6_SequenceAdmissionV3* admission)
{
    if (!policyValid(admission)) { xrtSetErrorKind(XERR_ARGUMENT); return NULL; }
    if (!admission->ops || (role!=XL6_SEQUENCE_ARRAY_V1 && role!=XL6_SEQUENCE_STACK_V1)) {
        xrtSetErrorKind(XERR_ARGUMENT); xl6SequenceAdmissionDropV3(admission); return NULL;
    }
    if (!xl6SequenceTupleV1(identity,admission->elementIdentity,admission->transfer,admission->size,admission->type)) {
        xl6SequenceAdmissionDropV3(admission); return NULL;
    }
    /* xtypedstack is xtypedarray; creating its common storage does not select
     * optional Stack algorithms in an Array-only artifact. */
    xtypedarray* storage=xrtTypedArrayCreate(xl6SequenceStorageTypeV1(admission->transfer,admission->type));
    return wrapAdmitted(storage,role,identity,admission->elementIdentity,admission->transfer,
        admission->size,admission->type,admission);
}
static xvalue* copyPinned(XL6_Sequence* owner, XL6_Sequence* append)
{
    xtypedarray* copy=xrtTypedArrayClone(owner->storage);
    if (!copy) { allocation(false); return NULL; }
    if (append && !xrtTypedArrayAppend(copy,append->storage)) {
        allocation(false);
        xerror* failure=xrtTakeError(); destroyStorage(copy);
        xrtClearError(); xrtSetErrorTake(failure); return NULL;
    }
    XL6_SequenceAdmissionV3 admission={0};
    if (!xl6SequenceAdmissionCopyV3(owner,&admission)) {
        xerror* failure=xrtTakeError(); destroyStorage(copy);
        xrtClearError(); xrtSetErrorTake(failure); return NULL;
    }
    xvalue* result=wrapAdmitted(copy,owner->role,owner->identity,owner->elementIdentity,
        owner->transfer,owner->size,owner->type,&admission);
    if (result && owner->projectionBound) {
        XL6_Sequence* target=xl6SequenceBeginRoleV1(result,owner->role,owner->identity,
            owner->elementIdentity,owner->transfer,owner->size,owner->type);
        bool ok=target && xl6SequenceBindProjectionRoleV1(target,owner->role,owner->projection);
        if (ok && owner->role==XL6_SEQUENCE_STACK_V1 && owner->resultArrayIdentity)
            ok=xl6SequenceBindStackResultArrayV1(target,owner->resultArrayIdentity);
        if (target) xl6SequenceEndV1(target);
        if (!ok) {
            xerror* failure=xrtTakeError(); xrtValueRelease(result); result=NULL;
            xrtClearError(); xrtSetErrorTake(failure);
        }
    }
    return result;
}
xvalue* xl6SequenceCloneRoleV1(const xvalue* value, XL6_SequenceRoleV1 role,
    uint64_t identity, uint64_t element, unsigned int transfer, size_t size, const xrttype* type)
{
    if (role!=XL6_SEQUENCE_ARRAY_V1 && role!=XL6_SEQUENCE_STACK_V1) {
        xrtSetErrorKind(XERR_ARGUMENT); return NULL;
    }
    XL6_Sequence* owner=xl6SequenceBeginReadRoleV1(value,role,identity,element,transfer,size,type);
    if (!owner) return NULL;
    xvalue* result=copyPinned(owner,NULL);
    xl6SequenceEndV1(owner); return result;
}
xvalue* xl6SequenceConcatPinnedV1(XL6_Sequence* left, XL6_Sequence* right)
{
    if (!left || !right || left->role!=XL6_SEQUENCE_ARRAY_V1 ||
        right->role!=XL6_SEQUENCE_ARRAY_V1 || left->iterator.prepared || right->iterator.prepared ||
        !xrtAtomic32Load(&left->busy,XMEMORY_ACQUIRE) ||
        !xrtAtomic32Load(&right->busy,XMEMORY_ACQUIRE)) {
        xrtSetErrorKind(XERR_ARGUMENT); return NULL;
    }
    if (!left->projectionBound || !right->projectionBound || !left->admission.ops ||
        left->identity!=right->identity || left->elementIdentity!=right->elementIdentity ||
        left->transfer!=right->transfer || left->size!=right->size || left->type!=right->type ||
        left->projection!=right->projection || !xl6SequenceAdmissionEquivalentV1(left,right)) {
        if (!xrtGetError()) xrtSetErrorKind(XERR_TYPE);
        return NULL;
    }
    size_t a=xrtTypedArrayCount(left->storage), b=xrtTypedArrayCount(right->storage);
    if (a>INT64_MAX || b>(uint64_t)INT64_MAX-a) {
        xrtSetErrorKind(XERR_RANGE); return NULL;
    }
    return copyPinned(left,right);
}
/* Identity callbacks receive captured handles from XRT's guarded call, not a
 * public Value which could be queried while BUSY. Pin the actual owner before
 * observing slots; native cursors are execution state, not value sequences. */
static bool identityBegin(XL6_Sequence* owner)
{
    bool ready = false;
    xrtownershipscope mutation = {0};
    mutationBegin(&mutation);
    if (!owner) xrtSetErrorKind(XERR_ARGUMENT);
    else if (owner->role == XL6_SEQUENCE_CURSOR_V1) xrtSetErrorKind(XERR_UNSUPPORTED);
    else if (owner->iterator.prepared) xrtSetErrorKind(XERR_STATE);
    else ready = beginBodyMode(owner,true);
    mutationEnd(&mutation);
    return ready;
}

static bool identityDomain(const XL6_Sequence* a, const XL6_Sequence* b)
{
    return a->role == b->role && a->identity == b->identity &&
        a->elementIdentity == b->elementIdentity && a->transfer == b->transfer &&
        a->size == b->size && a->type == b->type &&
        ((!a->admission.ops && !b->admission.ops) || samePolicy(&a->admission,&b->admission));
}

/* One equality implementation for direct language calls and dynamic identity.
 * The typed descriptor defines primitive/string semantics. Managed carriers
 * have structural/nominal equality, not a fabricated total-order Compare.
 * Futures use control-block reference identity, never their changing payload. */
/* TinyCC's PE writer does not implement C TLS relocations. Keep call-path
 * metadata on the native caller stack, indexed by the real XRT thread token.
 * The short lane lock protects only links/counters: no user callback, XRT
 * error construction, allocator or ownership transition runs while held.
 * Frames own no Value edges and require no per-thread heap/key retirement. */
typedef XL6_CollectionIdentityFrameV1 IdentityFrame;
typedef struct IdentityLane { xatomic32 lock; IdentityFrame* active; } IdentityLane;
static IdentityLane identityLanes[64];
static IdentityLane* identityLane(uint64 thread)
{ return &identityLanes[(thread * UINT64_C(0x9E3779B97F4A7C15)) >> 58]; }
static void identityLock(IdentityLane* lane)
{
    uint32 expected;
    do { expected = 0; } while (!xrtAtomic32CompareExchange(&lane->lock,&expected,1,
        XMEMORY_ACQUIRE,XMEMORY_RELAXED));
}
static void identityUnlock(IdentityLane* lane)
{ xrtAtomic32Store(&lane->lock,0,XMEMORY_RELEASE); }
bool xl6CollectionIdentityEnterV1(IdentityFrame* frame)
{
    if (!frame) { xrtSetErrorKind(XERR_ARGUMENT); return false; }
    if (frame->depth) { xrtSetErrorKind(XERR_STATE); return false; }
    xrtownershipscope observation = {0};
    mutationBegin(&observation); frame->thread = observation.Thread; mutationEnd(&observation);
    IdentityLane* lane = identityLane(frame->thread);
    identityLock(lane);
    IdentityFrame* prior = lane->active;
    while (prior && prior->thread != frame->thread) prior = prior->next;
    unsigned depth = prior ? prior->depth : 0;
    bool ready = depth < XL6_SEQUENCE_IDENTITY_DEPTH_MAX_V1;
    if (ready) {
        frame->depth = depth + 1; frame->next = lane->active; lane->active = frame;
    }
    identityUnlock(lane);
    if (!ready) xrtSetErrorKind(XERR_RANGE);
    return ready;
}
void xl6CollectionIdentityLeaveV1(IdentityFrame* frame)
{
    if (!frame || !frame->depth) abort(); /* Leave pairs only a successful Enter. */
    IdentityLane* lane = identityLane(frame->thread);
    identityLock(lane);
    IdentityFrame** link = &lane->active;
    while (*link && (*link)->thread != frame->thread) link = &(*link)->next;
    if (*link != frame) abort(); /* Internal per-thread call paths are LIFO. */
    *link = frame->next;
    *frame = (IdentityFrame){0}; identityUnlock(lane);
}
static bool equalPinnedBody(XL6_Sequence* a, XL6_Sequence* b)
{
    if (!identityDomain(a,b)) return false;
    if (a == b) return true;
    size_t count = xrtTypedArrayCount(a->storage);
    if (count != xrtTypedArrayCount(b->storage)) return false;
    for (size_t i = 0; i < count; ++i) {
        const void* left = xrtTypedArrayConstGet(a->storage,i);
        const void* right = xrtTypedArrayConstGet(b->storage,i);
        if (!left || !right) return false;
        bool equal;
        if (a->transfer == 3) {
            equal = xl6SequenceReferenceEqualV1(*(xvalue* const*)left,*(xvalue* const*)right);
        } else if (a->transfer == XL6_SEQUENCE_TRANSFER_FUTURE_REF_V1) {
            equal = *(xfuture* const*)left == *(xfuture* const*)right;
        } else if (a->transfer == XL6_SEQUENCE_TRANSFER_NATIVE_VALUE_V1) {
            const XL6_SequenceNativeValuePolicyV1* record=xl6SequenceNativeValuePolicyV1(&a->admission);
            if (!record) { xrtSetErrorKind(XERR_STATE); return false; }
            const xtypedsetkeypolicy* content=record->content;
            equal=content->Equal(left,right,content->UserData);
        } else {
            int order;
            if (!xrtTypeCompareValue(a->type,left,right,&order)) return false;
            equal = order == 0;
        }
        if (xrtGetError() || !equal) return false;
    }
    return true;
}
static bool equalPinned(XL6_Sequence* a, XL6_Sequence* b)
{
    IdentityFrame frame = {0};
    if (!xl6CollectionIdentityEnterV1(&frame)) return false;
    bool equal = equalPinnedBody(a,b);
    xl6CollectionIdentityLeaveV1(&frame); return equal;
}

static uint64 mixIdentity(uint64 hash, uint64 item)
{ return hash ^ (item + UINT64_C(0x9E3779B97F4A7C15) + (hash << 6) + (hash >> 2)); }

static uint64 identityHash(ptr opaque, ptr user)
{
    XL6_Sequence* owner = opaque;
    if (user) { xrtSetErrorKind(XERR_ARGUMENT); return 0; }
    if (!identityBegin(owner)) return 0;
    IdentityFrame frame = {0};
    if (!xl6CollectionIdentityEnterV1(&frame)) { xl6SequenceEndV1(owner); return 0; }
    size_t count = xrtTypedArrayCount(owner->storage);
    uint64 hash = mixIdentity(owner->identity,(uint64)owner->role);
    hash = mixIdentity(hash,owner->elementIdentity);
    hash = mixIdentity(hash,(uint64)count);
    bool ready = true;
    for (size_t i = 0; ready && i < count; ++i) {
        const void* slot = xrtTypedArrayConstGet(owner->storage,i);
        uint64 item;
        if (!slot) { ready = false; break; }
        if (owner->transfer == 3) {
            const xvalue* value = *(xvalue* const*)slot;
            ready = xrtValueHash(value ? value : xrtValueNull(),&item);
        } else if (owner->transfer == XL6_SEQUENCE_TRANSFER_FUTURE_REF_V1) {
            item = (uint64)(uintptr_t)*(xfuture* const*)slot;
        } else if (owner->transfer == XL6_SEQUENCE_TRANSFER_NATIVE_VALUE_V1) {
            const XL6_SequenceNativeValuePolicyV1* record=xl6SequenceNativeValuePolicyV1(&owner->admission);
            if (!record) { xrtSetErrorKind(XERR_STATE); ready=false; item=0; }
            else item=record->content->Hash(slot,record->content->UserData);
        } else {
            ready = xrtTypeHashValue(owner->type,slot,&item);
        }
        /* A custom typed callback may return a payload alongside an error.
         * Stop here; the guarded XRT Hash boundary discards this result. */
        if (xrtGetError()) ready = false;
        if (ready) hash = mixIdentity(hash,item);
    }
    xl6SequenceEndV1(owner);
    xl6CollectionIdentityLeaveV1(&frame);
    return ready ? hash : 0;
}

static bool identityEqual(ptr left, ptr right, ptr user)
{
    XL6_Sequence* a = left;
    XL6_Sequence* b = right;
    if (user) { xrtSetErrorKind(XERR_ARGUMENT); return false; }
    if (!identityBegin(a)) return false;
    if (b != a && !identityBegin(b)) { xl6SequenceEndV1(a); return false; }
    bool equal = equalPinned(a,b);
    if (b != a) xl6SequenceEndV1(b);
    xl6SequenceEndV1(a);
    return equal;
}

bool xl6SequenceEqualsRoleV1(const xvalue* left, const xvalue* right, XL6_SequenceRoleV1 role, uint64_t identity, uint64_t elementIdentity,
                      unsigned int transfer, size_t size, const xrttype* type)
{
    xerror* prior = xrtTakeError();
    XL6_Sequence* a = xl6SequenceBeginReadRoleV1(left,role,identity,elementIdentity,transfer,size,type);
    XL6_Sequence* b = a ? xl6SequenceBeginOtherReadV1(right,identity,elementIdentity,transfer,size,type,a) : NULL;
    /* Explicit typed equality requires compatible declared policies. The
     * separate dynamic identity callback may simply return false for two
     * different domains; it must not weaken this checked language boundary. */
    bool equal = b && xl6SequenceAdmissionEquivalentV1(a,b) && equalPinned(a,b);
    xerror* failure = xrtTakeError();
    if (b && b != a) xl6SequenceEndV1(b);
    if (a) xl6SequenceEndV1(a);
    xrtClearError();
    if (failure) { xrtErrorFree(prior); xrtClearError(); xrtSetErrorTake(failure); }
    else xrtSetErrorTake(prior);
    return !failure && equal;
}
bool xl6SequenceEqualsV1(const xvalue* left, const xvalue* right, uint64_t identity, uint64_t elementIdentity,
                      unsigned int transfer, size_t size, const xrttype* type)
{ return xl6SequenceEqualsRoleV1(left,right,XL6_SEQUENCE_ARRAY_V1,identity,elementIdentity,transfer,size,type); }

const xrttype* xl6SequenceStorageTypeV1(unsigned int transfer, const xrttype* type)
{ return transfer == 3 ? &referenceType : type; }
static XL6_Sequence* beginOther(const xvalue* value, uint64_t identity,
    uint64_t elementIdentity, unsigned int transfer, size_t size,
    const xrttype* type, XL6_Sequence* first,bool readOnly)
{
    if (!first || first->iterator.prepared || !xrtAtomic32Load(&first->busy,XMEMORY_ACQUIRE)) {
        xrtSetErrorKind(XERR_ARGUMENT); return NULL;
    }
    xrtownershipscope mutation = {0}; mutationBegin(&mutation);
    XL6_Sequence* other = borrow(value,identity,elementIdentity,transfer,size,type);
    if (other && (other->iterator.prepared || other->role!=first->role)) { xrtSetErrorKind(XERR_ARGUMENT); other=NULL; }
    if (other && other != first && !beginBodyMode(other,readOnly)) other = NULL;
    mutationEnd(&mutation); return other;
}
XL6_Sequence* xl6SequenceBeginOtherV1(const xvalue* value,uint64_t identity,uint64_t elementIdentity,
    unsigned int transfer,size_t size,const xrttype* type,XL6_Sequence* first)
{return beginOther(value,identity,elementIdentity,transfer,size,type,first,false);}
XL6_Sequence* xl6SequenceBeginOtherReadV1(const xvalue* value,uint64_t identity,uint64_t elementIdentity,
    unsigned int transfer,size_t size,const xrttype* type,XL6_Sequence* first)
{return beginOther(value,identity,elementIdentity,transfer,size,type,first,true);}
xtypedarray* xl6SequenceStorageV1(XL6_Sequence* owner)
{
    if (!owner || !xrtAtomic32Load(&owner->busy,XMEMORY_ACQUIRE) || owner->cleared)
        abort();
    return owner->storage;
}
#include "src/runtime/xl6_sequence_read_pin.inc"
