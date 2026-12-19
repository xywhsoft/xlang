#ifndef XL6_IR_CGEN_H
#define XL6_IR_CGEN_H

#include "src/ir/xl6_ir.h"

/* Deterministic C emission for lowered XLIR. */
int xl6IrCgenVerifyEmittable(const XL6_IrModule* module, XL6_DiagList* diags);
/* Optional single-use scope owned by the standalone compiler. Keep the
 * actual array layout alive from dependency selection through emission. */
typedef struct XL6_IrCgenArrayScope {
    struct XL6_IrCgenValueIndex *values, *previous;
} XL6_IrCgenArrayScope;
void xl6IrCgenEndArrayScope(XL6_IrCgenArrayScope* scope);
bool xl6IrCgenStorageReachable(const XL6_IrModule* module, const XL6_IrStorage* storage);
/* Borrowed immutable settings. Only instrumented modules carry these. */
typedef struct XL6_ProfileConfig {
    const char *output,*root,*frame,*configuration;
    const char *include[256],*exclude[256];
    const char* ranges[64];
    size_t includeCount,excludeCount,rangeCount;
    int method,subtree,manual,delayMs,durationMs,intervalMs,maxEvents,preview,followTasks;
} XL6_ProfileConfig;

typedef struct XL6_IrCgenOptions {
    /* Emit the stable xlang host/module entry even when the source consists
     * only of executable top-level statements. */
    int emitScriptEntry;
    /* Emit the process entry adapter only for executable artifacts. */
    int emitMainWrapper;
    /* Emit source-location probes from lowered XLIR spans. */
    int debugMode;
    const char* debugSourcePath;
    const char* debugSourceText;
    const struct XL6_SourceReport* debugReport;
    /* Deployment metadata is supplied by the verified compiler plan. Not
     * language inference, AST recovery or a scan of generated C. */
    const struct XL6_IrCgenEntryContractV1* entryContract;
    /* Process executable with statically selected native implementations. */
    bool staticNativeReadLoops;
    /* Standalone source executable whose native dependencies are visible to
     * the compiler. Host and mixed artifacts retain the public xlValue ABI. */
    bool exactExecutableNativeModules;
    /* Native archive with no host module entry or persistent module state. */
    bool emitStaticLibrary;
    /* Derived by Prepare only. All live closures are local, fixed calls. */
    bool directNamedCalls;
    XL6_IrCgenArrayScope* arrayScope;
    const XL6_ProfileConfig* profile;
    const unsigned char* profileSites;
} XL6_IrCgenOptions;
typedef struct XL6_IrCgenEntryContractV1 {
    size_t size;
    bool managed;
    const char* const* domains;
    size_t domainCount;
    const char* discoverSymbol;
} XL6_IrCgenEntryContractV1;
typedef int (*XL6_IrCgenNativeModuleVisitor)(void* context, const char* moduleName);
/* A single, synchronous artifact build borrows an immutable lowered module.
 * The entry ownership contract is filled in after dependency planning. Never
 * retain this analysis across compiler API calls or changes to the IR. */
typedef struct XL6_IrCgenNeeds {
#define XL6_IR_CGEN_NEED(Type, Field, Group) Type Field;
#include "src/cgen/xl6_ir_cgen_needs.inc"
#undef XL6_IR_CGEN_NEED
} XL6_IrCgenNeeds;
typedef struct XL6_IrCgenPlan {
    const XL6_IrModule* module;
    XL6_IrCgenOptions options;
    XL6_IrCgenNeeds needs;
} XL6_IrCgenPlan;
int xl6IrCgenPrepare(XL6_IrCgenPlan* plan, const XL6_IrModule* module,
    XL6_DiagList* diags, const XL6_IrCgenOptions* options);
int xl6IrCgenTypedAsyncEligible(const XL6_IrCgenPlan* plan);
bool xl6IrCgenPrivateByteOwners(const XL6_IrCgenPlan* plan);
int xl6IrCgenVisitNativeModulesForPlan(const XL6_IrCgenPlan* plan,
    XL6_IrCgenNativeModuleVisitor visitor, void* context);
int xl6IrCgenVisitResidentSymbolsForPlan(const XL6_IrCgenPlan* plan,
    XL6_IrCgenNativeModuleVisitor visitor, void* context);
int xl6IrCgenEmitPrepared(XL6_Output* out, const XL6_IrCgenPlan* plan, XL6_DiagList* diags);

/* Enumerates the native implementation requirements selected from verified
 * Lowered XLIR. Does not emit C, read AST, or inspect source/identifier text. */
int xl6IrCgenVisitNativeModules(const XL6_IrModule* module, XL6_DiagList* diags,
    const XL6_IrCgenOptions* options, XL6_IrCgenNativeModuleVisitor visitor, void* context);
/* Resident helper dependencies selected by the same verified feature closure
 * as emission. Symbol ownership is resolved by the artifact registry, never
 * by scanning generated C or overselecting every interned signature. */
int xl6IrCgenVisitResidentSymbols(const XL6_IrModule* module, XL6_DiagList* diags,
    const XL6_IrCgenOptions* options, XL6_IrCgenNativeModuleVisitor visitor, void* context);
int xl6IrCgenEmitCEx(XL6_Output* out, const XL6_IrModule* module,
                     XL6_DiagList* diags, const XL6_IrCgenOptions* options);
int xl6IrCgenEmitC(XL6_Output* out, const XL6_IrModule* module, XL6_DiagList* diags);
/* The public C surface is derived from the same lowered export ABI as the
 * implementation.  It deliberately has no AST/header-model dependency. */
/* Reports the exact C identifier bytes at the same emission site. The symbol
 * is the lowered declaration identity, never recovered from C spelling.
 * A nominal public union emits both its tag and typedef as kind="type" with
 * the same actual nominal declaration symbol and separate byte ranges. */
typedef int (*XL6_IrCgenHeaderBindingVisitor)(void* context, XL6_SymbolId symbol,
    const char* cName, const char* kind, size_t startByte, size_t endByte);
int xl6IrCgenEmitHeaderWithBindings(XL6_Output* out, const XL6_IrModule* module,
    const char* guardName, XL6_DiagList* diags,
    XL6_IrCgenHeaderBindingVisitor visitor, void* context);
int xl6IrCgenEmitHeader(XL6_Output* out, const XL6_IrModule* module,
                        const char* guardName, XL6_DiagList* diags);
int xl6IrCgenEmitStaticHeader(XL6_Output* out, const XL6_IrModule* module,
                              const char* guardName, XL6_DiagList* diags);

#endif
