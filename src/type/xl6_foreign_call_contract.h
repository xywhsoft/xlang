#ifndef XL6_FOREIGN_CALL_CONTRACT_H
#define XL6_FOREIGN_CALL_CONTRACT_H

#include "src/common/xl6_common.h"
#include "src/type/xl6_foreign_region_contract.h"
#include <string.h>

typedef enum XL6_ForeignLifetimeAbi {
    XL6_FOREIGN_LIFETIME_NONE=0,
    XL6_FOREIGN_LIFETIME_CALLER,
    XL6_FOREIGN_LIFETIME_OWNED,
    XL6_FOREIGN_LIFETIME_OWNER,
    XL6_FOREIGN_LIFETIME_CALLBACK
} XL6_ForeignLifetimeAbi;

typedef enum XL6_ForeignBorrowedViewResult {
    XL6_FOREIGN_VIEW_RESULT_NONE = 0,
    XL6_FOREIGN_VIEW_RESULT_TEXT,
    XL6_FOREIGN_VIEW_RESULT_BYTES,
    XL6_FOREIGN_VIEW_RESULT_OWNED_NATIVE,
    XL6_FOREIGN_VIEW_RESULT_OWNER_NATIVE,
    XL6_FOREIGN_VIEW_RESULT_BOOL_STATUS,
    XL6_FOREIGN_VIEW_RESULT_SCOPE_NATIVE,
    XL6_FOREIGN_VIEW_RESULT_INT_STATUS,
    XL6_FOREIGN_VIEW_RESULT_TEXT_FIELD,
    XL6_FOREIGN_VIEW_RESULT_BYTES_FIELD,
    XL6_FOREIGN_VIEW_RESULT_RETAINED_NATIVE,
    XL6_FOREIGN_VIEW_RESULT_BORROWED_VALUE,
    XL6_FOREIGN_VIEW_RESULT_CSTRING,
    /* Preserve the exact signed C result; values below successCode fail. */
    XL6_FOREIGN_VIEW_RESULT_INTEGER_MIN,
    XL6_FOREIGN_VIEW_RESULT_EXISTING_ROOT,
    /* A local write with an exact status and no diagnostic, callback or
     * allocation effect. Shared receivers still use checked admission. */
    XL6_FOREIGN_VIEW_RESULT_LOCAL_STATUS_LEAF
} XL6_ForeignBorrowedViewResult;

static inline int xl6ForeignResultIntStatus(XL6_ForeignBorrowedViewResult kind)
{return kind==XL6_FOREIGN_VIEW_RESULT_INT_STATUS || kind==XL6_FOREIGN_VIEW_RESULT_LOCAL_STATUS_LEAF;}
static inline int xl6ForeignResultTextView(XL6_ForeignBorrowedViewResult kind)
{return kind==XL6_FOREIGN_VIEW_RESULT_TEXT || kind==XL6_FOREIGN_VIEW_RESULT_TEXT_FIELD;}
static inline int xl6ForeignResultBytesView(XL6_ForeignBorrowedViewResult kind)
{return kind==XL6_FOREIGN_VIEW_RESULT_BYTES || kind==XL6_FOREIGN_VIEW_RESULT_BYTES_FIELD;}
static inline int xl6ForeignResultCountedField(XL6_ForeignBorrowedViewResult kind)
{return kind==XL6_FOREIGN_VIEW_RESULT_TEXT_FIELD || kind==XL6_FOREIGN_VIEW_RESULT_BYTES_FIELD;}

typedef enum XL6_ForeignInplaceKind {
    XL6_FOREIGN_INPLACE_NONE=0,
    XL6_FOREIGN_INPLACE_STATUS,
    XL6_FOREIGN_INPLACE_VOID
} XL6_ForeignInplaceKind;

typedef enum XL6_ForeignValueOutputKind {
    XL6_FOREIGN_VALUE_OUTPUT_NONE=0,
    XL6_FOREIGN_VALUE_OUTPUT_STATUS,
    XL6_FOREIGN_VALUE_OUTPUT_VOID,
    XL6_FOREIGN_VALUE_OUTPUT_MULTI_STATUS,
    XL6_FOREIGN_VALUE_OUTPUT_MULTI_VOID,
    XL6_FOREIGN_VALUE_OUTPUT_RECORD_STATUS,
    XL6_FOREIGN_VALUE_OUTPUT_RECORD_VOID,
    XL6_FOREIGN_VALUE_OUTPUT_NATIVE_SEQUENCE_STATUS,
    XL6_FOREIGN_VALUE_OUTPUT_OWNED_BYTES_STATUS,
    XL6_FOREIGN_VALUE_OUTPUT_OWNED_TEXT_STATUS,
    /* Logical ordinal zero is the exact C int return, not a pointer slot. */
    XL6_FOREIGN_VALUE_OUTPUT_MULTI_INT_VALUE
} XL6_ForeignValueOutputKind;

/* The output-mode byte authenticates sparse sizeof initializers and borrowed
 * output conversions. No additional fact slot is attached to every IR node. */
#define XL6_FOREIGN_VALUE_OUTPUT_SIZE_INITIALIZED 128u
#define XL6_FOREIGN_VALUE_OUTPUT_VIEW_CONVERTED 64u
#define XL6_FOREIGN_VALUE_OUTPUT_STATUS_LEAF 32u
#define XL6_FOREIGN_VALUE_OUTPUT_AUDITED 16u
#define XL6_FOREIGN_VALUE_OUTPUT_KIND_MASK 15u
static inline XL6_ForeignValueOutputKind xl6ForeignValueOutputBase(uint8 mode)
{return (XL6_ForeignValueOutputKind)(mode&XL6_FOREIGN_VALUE_OUTPUT_KIND_MASK);}
static inline int xl6ForeignValueOutputHasSize(uint8 mode)
{return (mode&XL6_FOREIGN_VALUE_OUTPUT_SIZE_INITIALIZED)!=0;}
static inline int xl6ForeignValueOutputHasView(uint8 mode)
{return (mode&XL6_FOREIGN_VALUE_OUTPUT_VIEW_CONVERTED)!=0;}
static inline int xl6ForeignValueOutputIsStatusLeaf(uint8 mode)
{return (mode&XL6_FOREIGN_VALUE_OUTPUT_STATUS_LEAF)!=0;}
static inline int xl6ForeignValueOutputIsStatusRead(uint8 mode)
{return mode==(XL6_FOREIGN_VALUE_OUTPUT_STATUS|XL6_FOREIGN_VALUE_OUTPUT_AUDITED);}
static inline int xl6ForeignValueOutputIsTrustedUtf8(uint8 mode)
{return mode==(XL6_FOREIGN_VALUE_OUTPUT_OWNED_TEXT_STATUS|XL6_FOREIGN_VALUE_OUTPUT_AUDITED);}
static inline int xl6ForeignValueOutputIsRecord(uint8 mode)
{return xl6ForeignValueOutputBase(mode)==XL6_FOREIGN_VALUE_OUTPUT_RECORD_STATUS || xl6ForeignValueOutputBase(mode)==XL6_FOREIGN_VALUE_OUTPUT_RECORD_VOID;}
static inline int xl6ForeignValueOutputIsVoid(uint8 mode)
{return xl6ForeignValueOutputBase(mode)==XL6_FOREIGN_VALUE_OUTPUT_VOID || xl6ForeignValueOutputBase(mode)==XL6_FOREIGN_VALUE_OUTPUT_MULTI_VOID || xl6ForeignValueOutputBase(mode)==XL6_FOREIGN_VALUE_OUTPUT_RECORD_VOID;}
static inline int xl6ForeignValueOutputIsOwned(uint8 mode)
{return xl6ForeignValueOutputBase(mode)==XL6_FOREIGN_VALUE_OUTPUT_OWNED_BYTES_STATUS || xl6ForeignValueOutputBase(mode)==XL6_FOREIGN_VALUE_OUTPUT_OWNED_TEXT_STATUS;}
static inline int xl6ForeignValueOutputHasReturn(uint8 mode)
{return xl6ForeignValueOutputBase(mode)==XL6_FOREIGN_VALUE_OUTPUT_MULTI_INT_VALUE;}
static inline int xl6ForeignValueOutputIsMulti(uint8 mode)
{return xl6ForeignValueOutputBase(mode)==XL6_FOREIGN_VALUE_OUTPUT_MULTI_STATUS || xl6ForeignValueOutputBase(mode)==XL6_FOREIGN_VALUE_OUTPUT_MULTI_VOID || xl6ForeignValueOutputHasReturn(mode);}
static inline int xl6ForeignValueOutputBitsValid(uint8 mode)
{
    return !(mode&~(XL6_FOREIGN_VALUE_OUTPUT_KIND_MASK|XL6_FOREIGN_VALUE_OUTPUT_SIZE_INITIALIZED|XL6_FOREIGN_VALUE_OUTPUT_VIEW_CONVERTED|XL6_FOREIGN_VALUE_OUTPUT_STATUS_LEAF|XL6_FOREIGN_VALUE_OUTPUT_AUDITED)) &&
        (!(mode&XL6_FOREIGN_VALUE_OUTPUT_AUDITED) || xl6ForeignValueOutputIsStatusRead(mode) ||
         xl6ForeignValueOutputIsTrustedUtf8(mode)) &&
        (!xl6ForeignValueOutputIsStatusLeaf(mode) || mode==(XL6_FOREIGN_VALUE_OUTPUT_STATUS|XL6_FOREIGN_VALUE_OUTPUT_STATUS_LEAF)) &&
        xl6ForeignValueOutputBase(mode)<=XL6_FOREIGN_VALUE_OUTPUT_MULTI_INT_VALUE &&
        (xl6ForeignValueOutputBase(mode)<XL6_FOREIGN_VALUE_OUTPUT_NATIVE_SEQUENCE_STATUS ||
         !(mode&(XL6_FOREIGN_VALUE_OUTPUT_SIZE_INITIALIZED|XL6_FOREIGN_VALUE_OUTPUT_VIEW_CONVERTED))) &&
        (!(xl6ForeignValueOutputHasSize(mode)||xl6ForeignValueOutputHasView(mode)) || xl6ForeignValueOutputBase(mode)!=XL6_FOREIGN_VALUE_OUTPUT_NONE);
}
/* Closed input-contract bits: expected callback-span count plus sparse input
 * schema presence. All decoders validate the same uint16 representation. */
#define XL6_FOREIGN_INPUT_CALLBACK_COUNT_MASK 127u
#define XL6_FOREIGN_INPUT_REGIONS_PRESENT 128u
#define XL6_FOREIGN_INPUT_PACKS_PRESENT 256u
#define XL6_FOREIGN_INPUT_ARRAY_GROUPS_PRESENT 512u
#define XL6_FOREIGN_INPUT_FIXED_PRESENT 1024u
#define XL6_FOREIGN_INPUT_SPAN_PREFIXES_PRESENT 2048u
#define XL6_FOREIGN_INPUT_DATA_SNAPSHOTS_PRESENT 4096u
#define XL6_FOREIGN_RESULT_DATA_SNAPSHOTS_PRESENT 8192u
#define XL6_FOREIGN_INPUT_ARRAY_PACKS_PRESENT 16384u
/* The constructor returns a fresh leaf whose rollback also serves as its
 * ordinary, synchronous, non-raising destructor. */
#define XL6_FOREIGN_FRESH_FACTORY 32768u
/* The same bit on a status-only instance method describes a non-retaining
 * receiver mutation. The method and factory result forms are disjoint. */
#define XL6_FOREIGN_LOCAL_RECEIVER XL6_FOREIGN_FRESH_FACTORY
/* On a plain void rollback declaration, the independent local drop
 * has no callbacks or diagnostic effects. */
#define XL6_FOREIGN_LOCAL_DROP XL6_FOREIGN_FRESH_FACTORY
static inline uint8 xl6ForeignInputCallbackCount(uint16 facts)
{return (uint8)(facts&XL6_FOREIGN_INPUT_CALLBACK_COUNT_MASK);}
static inline int xl6ForeignInputHasRegions(uint16 facts)
{return (facts&XL6_FOREIGN_INPUT_REGIONS_PRESENT)!=0;}
static inline int xl6ForeignInputHasPacks(uint16 facts)
{return (facts&XL6_FOREIGN_INPUT_PACKS_PRESENT)!=0;}
static inline int xl6ForeignInputHasArrayGroups(uint16 facts)
{return (facts&XL6_FOREIGN_INPUT_ARRAY_GROUPS_PRESENT)!=0;}
static inline int xl6ForeignInputHasArrayPacks(uint16 facts)
{return (facts&XL6_FOREIGN_INPUT_ARRAY_PACKS_PRESENT)!=0;}
static inline int xl6ForeignInputHasFixedInputs(uint16 facts)
{return (facts&XL6_FOREIGN_INPUT_FIXED_PRESENT)!=0;}
static inline int xl6ForeignInputHasSpanPrefixes(uint16 facts)
{return (facts&XL6_FOREIGN_INPUT_SPAN_PREFIXES_PRESENT)!=0;}
static inline int xl6ForeignInputHasDataSnapshots(uint16 facts)
{return (facts&XL6_FOREIGN_INPUT_DATA_SNAPSHOTS_PRESENT)!=0;}
static inline int xl6ForeignResultHasDataSnapshots(uint16 facts)
{return (facts&XL6_FOREIGN_RESULT_DATA_SNAPSHOTS_PRESENT)!=0;}
static inline int xl6ForeignHasDataSnapshots(uint16 facts)
{return xl6ForeignInputHasDataSnapshots(facts) || xl6ForeignResultHasDataSnapshots(facts);}
static inline int xl6ForeignInputMappingsValid(uint16 facts)
{return !(facts&~(XL6_FOREIGN_INPUT_CALLBACK_COUNT_MASK|XL6_FOREIGN_INPUT_REGIONS_PRESENT|XL6_FOREIGN_INPUT_PACKS_PRESENT|XL6_FOREIGN_INPUT_ARRAY_GROUPS_PRESENT|XL6_FOREIGN_INPUT_FIXED_PRESENT|XL6_FOREIGN_INPUT_SPAN_PREFIXES_PRESENT|XL6_FOREIGN_INPUT_DATA_SNAPSHOTS_PRESENT|XL6_FOREIGN_RESULT_DATA_SNAPSHOTS_PRESENT|XL6_FOREIGN_INPUT_ARRAY_PACKS_PRESENT|XL6_FOREIGN_FRESH_FACTORY)) && xl6ForeignInputCallbackCount(facts)<=64 && (!xl6ForeignInputHasArrayPacks(facts) ||
    (xl6ForeignInputHasPacks(facts) && xl6ForeignInputHasArrayGroups(facts)));}
static inline int xl6ForeignInputMappingsEmpty(uint16 facts)
{return xl6ForeignInputMappingsValid(facts) && !facts;}
static inline int xl6ForeignInputMappingsSet(size_t callbacks,int regions,int packs,uint16* output)
{
    if(callbacks>64 || (regions!=0 && regions!=1) || (packs!=0 && packs!=1) || !output)return 0;
    *output=(uint16)(callbacks|(regions ? XL6_FOREIGN_INPUT_REGIONS_PRESENT:0)|(packs ? XL6_FOREIGN_INPUT_PACKS_PRESENT:0));return 1;
}

/* Closed declaration facts. Const addresses exist only during one call;
 * they do not introduce a language reference or an escaping pointer. */
typedef struct XL6_ForeignCallFacts {
    uint64 constAggregateAddresses;
    /* Capture-free no-raise C entries. The declaration author guarantees
     * that module code and globals outlive every native use of the address. */
    uint64 staticCallbackAddresses;
    /* Synchronous non-escaping text/byte views, preserving exact byte lengths. */
    uint64 textViews;
    uint64 bytesViews;
    uint64 terminatedStrings;
    /* Exactly two C slots: span pointer/count or synchronous callback/userdata. */
    uint64 physicalPairs;
    uint64 retainedCallbacks;
    uint64 controlViews;
    /* Closed byte enums, never written through enum*. Their placement leaves
     * room for input bits while keeping the declaration record at 88 B. */
    uint8 borrowedViewResult;
    uint8 valueOutput;
    uint8 receiverDereference;
    uint8 inplaceOutput; /* XL6_ForeignInplaceKind, not a Boolean. */
    uint16 inputMappingFacts;
    uint8 spanPrefixCount; /* Uses existing padding; authenticates sparse prefix rows. */
    uint8 dataSnapshotCount; /* Remaining padding; authenticates sparse snapshot rows. */
    uint32 resultOwnerIndexPlusOne;
    uint32 outputIndexPlusOne;
    int32 successCode;
    uint32 rollbackSymbol;
} XL6_ForeignCallFacts;

/* One physical pointer-output slot borrows an existing managed owner graph.
 * It transfers no native reference, and therefore has no rollback operation.
 * Keep this distinct from trivial outputs and owning/constructing factories. */
static inline int xl6ForeignBorrowedOwnerOutput(const XL6_ForeignCallFacts* facts)
{
    return facts && (facts->valueOutput==XL6_FOREIGN_VALUE_OUTPUT_STATUS ||
        facts->valueOutput==XL6_FOREIGN_VALUE_OUTPUT_VOID) &&
        facts->borrowedViewResult==XL6_FOREIGN_VIEW_RESULT_OWNER_NATIVE &&
        facts->outputIndexPlusOne && facts->resultOwnerIndexPlusOne &&
        !facts->rollbackSymbol && !facts->inplaceOutput && !facts->receiverDereference &&
        (facts->valueOutput!=XL6_FOREIGN_VALUE_OUTPUT_VOID || !facts->successCode);
}

static inline int xl6ForeignCallFactsEqual(const XL6_ForeignCallFacts* a,const XL6_ForeignCallFacts* b)
{
    return a->constAggregateAddresses==b->constAggregateAddresses && a->staticCallbackAddresses==b->staticCallbackAddresses &&
        a->textViews==b->textViews && a->bytesViews==b->bytesViews && a->terminatedStrings==b->terminatedStrings &&
        a->physicalPairs==b->physicalPairs && a->retainedCallbacks==b->retainedCallbacks && a->controlViews==b->controlViews &&
        a->borrowedViewResult==b->borrowedViewResult && a->resultOwnerIndexPlusOne==b->resultOwnerIndexPlusOne &&
        a->outputIndexPlusOne==b->outputIndexPlusOne && a->successCode==b->successCode && a->rollbackSymbol==b->rollbackSymbol &&
        a->valueOutput==b->valueOutput && a->receiverDereference==b->receiverDereference && a->inplaceOutput==b->inplaceOutput &&
        xl6ForeignInputMappingsValid(a->inputMappingFacts) && xl6ForeignInputMappingsValid(b->inputMappingFacts) &&
        xl6ForeignInputCallbackCount(a->inputMappingFacts)==xl6ForeignInputCallbackCount(b->inputMappingFacts) &&
        xl6ForeignInputHasRegions(a->inputMappingFacts)==xl6ForeignInputHasRegions(b->inputMappingFacts) &&
        xl6ForeignInputHasPacks(a->inputMappingFacts)==xl6ForeignInputHasPacks(b->inputMappingFacts) &&
        xl6ForeignInputHasArrayGroups(a->inputMappingFacts)==xl6ForeignInputHasArrayGroups(b->inputMappingFacts) &&
        xl6ForeignInputHasArrayPacks(a->inputMappingFacts)==xl6ForeignInputHasArrayPacks(b->inputMappingFacts) &&
        xl6ForeignInputHasFixedInputs(a->inputMappingFacts)==xl6ForeignInputHasFixedInputs(b->inputMappingFacts) &&
        !((a->inputMappingFacts^b->inputMappingFacts)&XL6_FOREIGN_FRESH_FACTORY) &&
        xl6ForeignInputHasSpanPrefixes(a->inputMappingFacts)==xl6ForeignInputHasSpanPrefixes(b->inputMappingFacts) &&
        xl6ForeignInputHasDataSnapshots(a->inputMappingFacts)==xl6ForeignInputHasDataSnapshots(b->inputMappingFacts) &&
        xl6ForeignResultHasDataSnapshots(a->inputMappingFacts)==xl6ForeignResultHasDataSnapshots(b->inputMappingFacts) &&
        a->spanPrefixCount==b->spanPrefixCount && a->dataSnapshotCount==b->dataSnapshotCount;
}

/* Snapshot conversion changes the logical admission, never the C signature.
 * Each declaration retains its own verified rows and raising preparation. */
static inline int xl6ForeignCallFactsPhysicalEqual(XL6_ForeignCallFacts a,XL6_ForeignCallFacts b)
{
    a.inputMappingFacts&=~(XL6_FOREIGN_INPUT_DATA_SNAPSHOTS_PRESENT|XL6_FOREIGN_RESULT_DATA_SNAPSHOTS_PRESENT);
    b.inputMappingFacts&=~(XL6_FOREIGN_INPUT_DATA_SNAPSHOTS_PRESENT|XL6_FOREIGN_RESULT_DATA_SNAPSHOTS_PRESENT);
    a.dataSnapshotCount=b.dataSnapshotCount=0;
    return xl6ForeignCallFactsEqual(&a,&b);
}

/* Input indices include a native receiver after closure. Result ordinals use
 * a disjoint tagged namespace, preserving the 12-byte sparse row and 88-byte
 * facts record. The declaration count authenticates both directions. */
#define XL6_FOREIGN_DATA_SNAPSHOT_RESULT UINT32_C(0x80000000)
typedef struct XL6_ForeignDataSnapshotContract {
    uint32 declaration,parameter,logicalType;
} XL6_ForeignDataSnapshotContract;

/* Ownership helpers have one exact raw owner input and no physical input
 * rewrites. Release may report int status through the existing checked-result
 * contract; this is independent of its logical void result. */
static inline int xl6ForeignCallIsLocalDrop(const XL6_ForeignCallFacts* f)
{
    const XL6_ForeignCallFacts drop={.inputMappingFacts=XL6_FOREIGN_LOCAL_DROP};
    return f && xl6ForeignCallFactsEqual(f,&drop);
}

static inline int xl6ForeignOwnershipHelperFacts(const XL6_ForeignCallFacts* f,int retain)
{
    if (!retain && xl6ForeignCallIsLocalDrop(f)) return 1;
    return f && !f->constAggregateAddresses && !f->staticCallbackAddresses && !f->textViews && !f->bytesViews &&
        !f->terminatedStrings && !f->physicalPairs && !f->retainedCallbacks && !f->controlViews &&
        !f->resultOwnerIndexPlusOne && !f->outputIndexPlusOne && !f->rollbackSymbol && !f->valueOutput &&
        !f->receiverDereference && !f->inplaceOutput && xl6ForeignInputMappingsEmpty(f->inputMappingFacts) &&
        (f->borrowedViewResult==XL6_FOREIGN_VIEW_RESULT_NONE ? !f->successCode :
         !retain && f->borrowedViewResult==XL6_FOREIGN_VIEW_RESULT_INT_STATUS);
}

/* Ordinals follow the language return list. A preserved C int return occupies
 * ordinal zero with physicalIndex UINT32_MAX; real output slots still increase. */
typedef struct XL6_ForeignOutputContract {
    uint32 declaration,ordinal,physicalIndex;
} XL6_ForeignOutputContract;

  /* Only outputs with an explicit sizeof initializer occupy a row. The typed
   * IR closes recordType and fieldDeclaration/fieldType before publication.
   * A physical borrowed output-record group has ordinal 0 and all three type/
   * declaration identities zero: its exact C struct and unsigned size member
   * are proved by the authoritative native header, not a logical result type. */
typedef struct XL6_ForeignOutputSizeContract {
    uint32 declaration,physicalIndex,ordinal,recordType,fieldDeclaration,fieldType;
    char field[64];
} XL6_ForeignOutputSizeContract;

typedef enum XL6_ForeignRetainSuccess {
    XL6_FOREIGN_RETAIN_ZERO = 1,
    XL6_FOREIGN_RETAIN_POSITIVE
} XL6_ForeignRetainSuccess;
typedef enum XL6_ForeignOutputConversion {
    XL6_FOREIGN_OUTPUT_CONVERSION_INVALID=0,
    XL6_FOREIGN_OUTPUT_CONVERSION_TEXT,
    XL6_FOREIGN_OUTPUT_CONVERSION_BYTES,
    XL6_FOREIGN_OUTPUT_CONVERSION_RETAINED_NATIVE,
    XL6_FOREIGN_OUTPUT_CONVERSION_CSTRING,
    XL6_FOREIGN_OUTPUT_CONVERSION_OWNED_VALUE,
    XL6_FOREIGN_OUTPUT_CONVERSION_BORROWED_VALUE,
    XL6_FOREIGN_OUTPUT_CONVERSION_OWNER_VIEW
} XL6_ForeignOutputConversion;
/* Physical borrowed text/bytes outputs become owned logical values before
 * input/callback scopes end. OWNED_VALUE instead consumes one resident-XRT
 * xvalue reference, including all of its native resource/code responsibilities.
 * BORROWED_VALUE retains an xvalue field from a borrowed output record.
 * OWNER_VIEW watches a child field under the instance receiver's root.
 * Ordinary outputs occupy no row. */
typedef struct XL6_ForeignOutputViewContract {
    uint32 declaration,physicalIndex,ordinal,logicalType;
    XL6_ForeignOutputConversion conversion;
    uint32 retainSymbol,rollbackSymbol;
    XL6_ForeignRetainSuccess retainSuccess;
} XL6_ForeignOutputViewContract;

/* An explicitly borrowed native record is physical output storage, never a
 * language record. Its fields project to independent logical tuple values. */
typedef struct XL6_ForeignOutputRecordContract {
    uint32 declaration,physicalIndex;
    char recordCName[64];
} XL6_ForeignOutputRecordContract;
typedef struct XL6_ForeignOutputFieldContract {
    uint32 declaration,ordinal,logicalType;
    char field[64];
} XL6_ForeignOutputFieldContract;

/* Only parameters which explicitly add pointee constness occupy a row. */
typedef struct XL6_ForeignPointerQualifierContract {
    uint32 declaration,parameter;
    char cName[80];
} XL6_ForeignPointerQualifierContract;
typedef struct XL6_ForeignFunctionHeaderContract {
    uint32 declaration;
    char header[256];
} XL6_ForeignFunctionHeaderContract;

/* A callable C-record field is a distinct operation, never a global symbol.
 * Only declarations which request it occupy a row; ordinary nodes stay 88 B. */
typedef struct XL6_ForeignFieldCallContract {
    uint32 declaration;
    char field[64];
    /* Empty means the native table itself; otherwise pass its pointer field.
     * The logical receiver and its scope/ownership remain the table. */
    char receiverField[64],receiverCName[80];
} XL6_ForeignFieldCallContract;

/* Sparse per-declaration physical expansions, stored only for parameters
 * which request them. No fixed array is attached to every call or IR node. */
typedef enum XL6_ForeignParameterKind {
    XL6_FOREIGN_PARAMETER_SPAN = 1,
    XL6_FOREIGN_PARAMETER_RETAINED_CALLBACK,
    XL6_FOREIGN_PARAMETER_SYNC_CALLBACK
} XL6_ForeignParameterKind;
typedef enum XL6_ForeignSpanCountAbi {
    XL6_FOREIGN_SPAN_COUNT_SIZE = 1,
    XL6_FOREIGN_SPAN_COUNT_INT,
    XL6_FOREIGN_SPAN_COUNT_U64,
    XL6_FOREIGN_FIELD_COUNT_INT_OR_CSTRING
} XL6_ForeignSpanCountAbi;
static inline const char* xl6ForeignSpanCountCName(XL6_ForeignSpanCountAbi kind)
{return kind==XL6_FOREIGN_SPAN_COUNT_INT ? "int":kind==XL6_FOREIGN_SPAN_COUNT_SIZE ? "size_t":kind==XL6_FOREIGN_SPAN_COUNT_U64 ? "uint64_t":NULL;}
#include "src/type/xl6_foreign_pack_contract.h"
#include "src/type/xl6_foreign_array_contract.h"
/* Only counted native field projections allocate a row. Ordinary fields,
 * calls and IR nodes carry no fixed-size C identifier/length strings. */
typedef struct XL6_ForeignFieldLengthContract {
    uint32 declaration;
    char field[64];
    XL6_ForeignSpanCountAbi countAbi;
} XL6_ForeignFieldLengthContract;

/* Only in-place record factories carry storage/adoption metadata. The record
 * name is checked against the exact pointer type by the authoritative C header;
 * native storage must be independently xrt-allocated, never language stack data. */
typedef enum XL6_ForeignStorageKind {
    XL6_FOREIGN_STORAGE_POLICY = 1,
    XL6_FOREIGN_STORAGE_NATIVE_ADOPTION
} XL6_ForeignStorageKind;
typedef struct XL6_ForeignStorageContract {
    uint32 declaration;
    uint32 adoptSymbol;
    int32 successCode;
    XL6_ForeignStorageKind kind;
    char recordCName[64];
} XL6_ForeignStorageContract;

/* A borrowed native result acquires one independent native reference before
 * input cleanup. Each admitted language root owns precisely that reference. */
typedef struct XL6_ForeignRetainContract {
    uint32 declaration,retainSymbol,rollbackSymbol;
    XL6_ForeignRetainSuccess success;
} XL6_ForeignRetainContract;

/* Two native callback slots form one callback-lifetime view. Ordinary spans
 * count bytes. An explicitly declared typed span counts read-only elements.
 * A nonzero fixedCount replaces the physical count parameter in a typed span.
 * The native publisher owns span storage. An owned output instead projects
 * one native pointer slot through an initially empty stack slot and names
 * a consuming rollback function. A region uses the second native slot as
 * its signed int stride and derives extents from the declared arguments. */
typedef struct XL6_ForeignCallbackRegionExtent {
    uint32 argument;
    char field[64];
} XL6_ForeignCallbackRegionExtent;
#define XL6_FOREIGN_CALLBACK_REGION_OBSERVED 64u

typedef struct XL6_ForeignCallbackRegionObserver {
    char function[96],record[96];
    uint32 inputs[2];
} XL6_ForeignCallbackRegionObserver;

typedef struct XL6_ForeignCallbackSpanContract {
    uint32 declaration,parameter,argument;
    XL6_ForeignSpanCountAbi countAbi;
    uint32 countsElements,fixedCount;
    char pointerCName[128];
    char rollbackCName[96];
    uint32 regionUnitBytes,regionNullable;
    XL6_ForeignCallbackRegionExtent regionWidth,regionHeight;
    XL6_ForeignCallbackRegionObserver regionObserver;
} XL6_ForeignCallbackSpanContract;

static inline bool xl6ForeignCallbackOwnedOutput(const XL6_ForeignCallbackSpanContract* row)
{
    return row && row->rollbackCName[0] != 0;
}

static inline bool xl6ForeignCallbackRegion(const XL6_ForeignCallbackSpanContract* row)
{
    return row && row->regionUnitBytes != 0;
}

static inline int xl6ForeignOwnedOutputPointeeName(const char* name, char* element, size_t capacity)
{
    if (!name) return 0;
    const char* end = strchr(name, '*');
    if (!end || end[1] != '*' || end[2]) return 0;
    while (end > name && end[-1] == ' ') --end;
    size_t length = (size_t)(end - name);
    if (!length || length >= capacity) return 0;
    memcpy(element, name, length);
    element[length] = 0;
    return strcmp(element, "void") != 0;
}

static inline bool xl6ForeignCallbackSpanPointerValid(const char* name)
{
    if(!strncmp(name,"const ",6))name+=6;
    return !strcmp(name,"void*") || !strcmp(name,"uint8_t*") ||
        !strcmp(name,"unsigned char*") || !strcmp(name,"char*");
}

static inline int xl6ForeignCallbackSpanPointeeName(const char* pointer,char* type,size_t capacity)
{
    if(!pointer || strncmp(pointer,"const ",6))return 0;
    const char* base=pointer+6;
    const char* end=strchr(base,'*');
    if(!end || end[1])return 0;
    while(end>base && end[-1]==' ')--end;
    size_t size=(size_t)(end-base);
    if(!size || size>=capacity)return 0;
    memcpy(type,base,size);
    type[size]=0;
    return strcmp(type,"void")!=0;
}

static inline bool xl6ForeignCallbackSpanWritable(const XL6_ForeignCallbackSpanContract* row)
{
    return strncmp(row->pointerCName,"const ",6)!=0;
}

/* One logical native view supplies its complete pointee by value. Parameter
 * indices include the implicit receiver; this never expands physical slots. */
typedef struct XL6_ForeignValueContract {
    uint32 declaration,parameter;
    char cName[64];
} XL6_ForeignValueContract;

typedef enum XL6_ForeignCallbackResultKind {
    XL6_FOREIGN_CALLBACK_RESULT_TRIVIAL = 0,
    XL6_FOREIGN_CALLBACK_RESULT_OWNED_TEXT
} XL6_ForeignCallbackResultKind;

typedef enum XL6_ForeignCallbackUserMode {
    XL6_FOREIGN_CALLBACK_USER_LAST = 0,
    XL6_FOREIGN_CALLBACK_USER_FIRST,
    XL6_FOREIGN_CALLBACK_USER_RECEIVER
} XL6_ForeignCallbackUserMode;

typedef struct XL6_ForeignParameterContract {
    uint32 declaration;
    uint32 parameter; /* Explicit language parameter, excluding receiver. */
    XL6_ForeignParameterKind kind;
    char pointerCName[128];
    char elementCName[128];
    char header[256]; /* Optional authoritative header for span/callback C entry. */
    XL6_ForeignSpanCountAbi countAbi;
    bool readOnly;
    uint32 spanLimitIndexPlusOne; /* Explicit int64 byte limit; 0 uses the complete span. */
    char callbackOwnerCName[64];
    char callbackTypeCName[80]; /* Sealed XLIR typedef, empty before normalization. */
    uint32 callbackOwnerIndexPlusOne; /* Includes the implicit receiver. */
    int32 callbackFailureCode;
    XL6_ForeignCallbackUserMode callbackUserMode;
    XL6_ForeignCallbackResultKind callbackResultKind;
} XL6_ForeignParameterContract;

#include "src/type/xl6_foreign_native_sequence_contract.h"
#include "src/type/xl6_foreign_owned_output_contract.h"
#endif
