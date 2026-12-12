#include "analysis/frontend_internal.h"
#include <stdio.h>
#ifdef XLS_NATIVE_AST_PACKAGE_FIELDS
/* Component projection fixtures use the actual generated semantic TU.
 * Synthetic baselines exercise the exact delta representation/ownership;
 * real compiler/key/IR integration must also be verified independently. */
#include "xl6_sem.c"
#include "analysis/check.h"
#include "analysis/frontend_entry_cache.h"
#include "analysis/module_store.h"
static unsigned checks;
static int tracking,overflow,faultActive;
static size_t tracked,faultSeen,faultAt,faultDenied;
static void* allocations[128];
void* __real_xrtCalloc(size_t,size_t);void __real_xrtFree(void*);
bool __real_xrtStrBufReserve(xstrbuf*,size_t);void __real_xrtStrBufFree(xstrbuf*);
static int refuse(void){if(faultActive && ++faultSeen==faultAt){++faultDenied;return 1;}return 0;}
static void remember(void* p)
{
 if(!p || !tracking)return;
 for(size_t i=0;i<128;++i)if(allocations[i]==p)return;
 for(size_t i=0;i<128;++i)if(!allocations[i]){allocations[i]=p;++tracked;return;}
 overflow=1;
}
static void forget(void* p)
{if(p)for(size_t i=0;i<128;++i)if(allocations[i]==p){allocations[i]=NULL;--tracked;return;}}
void* __wrap_xrtCalloc(size_t n,size_t s)
{if(refuse())return NULL;void* p=__real_xrtCalloc(n,s);remember(p);return p;}
void __wrap_xrtFree(void* p){forget(p);__real_xrtFree(p);}
bool __wrap_xrtStrBufReserve(xstrbuf* b,size_t n)
{if(refuse())return false;char* before=b->Data;bool okay=__real_xrtStrBufReserve(b,n);if(before!=b->Data){forget(before);remember(b->Data);}return okay;}
void __wrap_xrtStrBufFree(xstrbuf* b){forget(b->Data);__real_xrtStrBufFree(b);}
#define CHECK(v) do{++checks;if(!(v)){fprintf(stderr,"analysis_semantic_final_input_test:%d:%s\n",__LINE__,#v);return 0;}}while(0)
typedef struct fixture {XL6_AstNode* function;XL6_AstNode* rawType;xls_sem_unit* unit;} fixture;
static XL6_AstNode* node(XL6_AstKind kind,const char* text)
{
 XL6_AstNode* n=xl6AstNew(kind,NULL);if(n && text){n->text=xrtStrDup(text);if(!n->text){xl6AstFree(n);return NULL;}}return n;
}
static int pathKeys(void)
{
 char first[]="entry.xl", alias[]="entry.xl", empty[]="";
 const char* names[]={NULL,first,alias,empty,"entry","import.xl","types.xl","generated.xl",alias,empty,NULL};
 const size_t ids[]={0,1,1,2,3,4,5,6,1,2,0};
 const int added[]={0,1,0,1,1,1,1,1,0,0,0};
 xls_sem_key_paths ordinary={0}, eager={0};
 xls_ir_key_paths ir={0};
 xstrbuf ordinaryKey={0}, eagerKey={0};
 CHECK(first!=&alias[0] && xlsKeyPathMapInit(&eager.paths));
 for(size_t i=0;i<sizeof(names)/sizeof(*names);++i){
  size_t id,bytes;int isNew;
  CHECK(xlsIrKeyPath(&ir,names[i],&id,&bytes,&isNew));
  CHECK(id==ids[i] && isNew==added[i] && bytes==(isNew ? strlen(names[i]) : 0));
  CHECK(xlsSemKeySource(&ordinaryKey,names[i],&ordinary));
  CHECK(xlsSemKeySource(&eagerKey,names[i],&eager));
  CHECK(ordinaryKey.Size==eagerKey.Size && !memcmp(ordinaryKey.Data,eagerKey.Data,ordinaryKey.Size));
  CHECK(ir.paths.mapReady==(i>=3) && ordinary.paths.mapReady==(i>=3));
 }
 CHECK(ir.paths.count==6 && ordinary.paths.count==6 && eager.paths.count==6);
 xlsKeyPathMapRelease(&ir.paths);
 xlsKeyPathMapRelease(&ordinary.paths);
 xlsKeyPathMapRelease(&eager.paths);
 xrtStrBufFree(&ordinaryKey);
 xrtStrBufFree(&eagerKey);
 return 1;
}
static int irKeyWrites(void)
{
 const uint64_t packed[]={UINT64_C(0x8000000100800001),XL6_AST_TYPE,3};
 unsigned char literal[]={'a',0,'b'};
 const XL6_AstNode nodes[]={
  {0},{.text=""},{.text="int"},{.text="中文",.doc=""},
  {.text="int",.compiledPackageLink=""},{.text="int",.compiledPackageLink="pkg:类型"},
  {.text="bytes",.doc="doc",.literalData=literal,.literalSize=sizeof(literal)},
  {.text="source"}
 };
 for(size_t i=0;i<sizeof(nodes)/sizeof(*nodes);++i){
  const XL6_AstNode* n=&nodes[i];
  size_t text=n->text ? strlen(n->text) : 0,doc=n->doc ? strlen(n->doc) : 0;
  const char* path=i+1==sizeof(nodes)/sizeof(*nodes) ? "entry.xl" : "";
  xstrbuf ref={0};
  CHECK(xlsSemKeyBytes(&ref,packed,sizeof(packed)) && xlsSemKeyBytes(&ref,n->text,text) &&
        xlsSemKeyBytes(&ref,n->doc,doc) && xlsSemKeyBytes(&ref,path,strlen(path)) &&
        xlsSemKeyBytes(&ref,n->literalData,n->literalSize) && xlsSemKeyText(&ref,n->compiledPackageLink));
  for(size_t spare=ref.Size-1;spare<=ref.Size+1;++spare){
   xstrbuf actual={0};
   CHECK(xrtStrBufReserve(&actual,ref.Size+16));
   size_t prefix=actual.Capacity-spare;
   memset(actual.Data,0x55,actual.Capacity+1);
   actual.Size=prefix;actual.Data[prefix]=0;
   CHECK(xlsIrKeyAppend(&actual,packed,sizeof(packed),n,text,doc,path,strlen(path)));
   CHECK(actual.Size==prefix+ref.Size && !memcmp(actual.Data+prefix,ref.Data,ref.Size+1));
   CHECK(actual.Data[prefix-1]==0x55);
   if(spare>ref.Size)CHECK(actual.Data[actual.Size+1]==0x55);
   xrtStrBufFree(&actual);
  }
  xrtStrBufFree(&ref);
 }
 /* Spare allocation must not bypass the independent key budget. */
 xstrbuf limited={0};
 CHECK(xrtStrBufReserve(&limited,XLS_SEM_KEY_BYTES+16));
 limited.Size=XLS_SEM_KEY_BYTES-sizeof(packed)-1;limited.Data[limited.Size]=0;
 CHECK(!xlsIrKeyAppend(&limited,packed,sizeof(packed),&nodes[0],0,0,NULL,0));
 CHECK(limited.Size==XLS_SEM_KEY_BYTES && !limited.Data[limited.Size]);
 xrtStrBufFree(&limited);
 return 1;
}
static int scalarKeys(void)
{
 const unsigned char widest[]={255,255,255,255,255,255,255,255,255,1};
 xstrbuf encoded={0};
 CHECK(xlsSemKeyNumber(&encoded,UINT64_MAX) && encoded.Size==sizeof(widest));
 CHECK(!memcmp(encoded.Data,widest,sizeof(widest)));
 xrtStrBufFree(&encoded);

 const XL6_AstNode nodes[]={
  {0},
  {.kind=XL6_AST_FUNC,.flags=128,.literalSize=127,.literalScalar=UINT32_MAX,
   .semanticTypeAbiId=UINT64_C(0x8000000000000000),.semanticSymbolId=129,
   .semanticRegionId=16383,.semanticTargetRegionId=16384,.childCount=7,
   .semanticReceiverSymbolId=2,.compiledPackageError=1,.compiledPackageRoot=3},
 };
 for(size_t n=0;n<sizeof(nodes)/sizeof(*nodes);++n){
  uint64_t fields[XLS_SEM_KEY_FIELDS], mask=0;
  xstrbuf separate={0}, batched={0};
  xlsSemKeyScalars(&nodes[n],fields);
  for(size_t i=0;i<XLS_SEM_KEY_FIELDS;++i)if(fields[i])mask|=UINT64_C(1)<<i;
  CHECK(xlsSemKeyNumber(&separate,1) && xlsSemKeyNumber(&separate,mask));
  for(size_t i=0;i<XLS_SEM_KEY_FIELDS;++i)if(fields[i])CHECK(xlsSemKeyNumber(&separate,fields[i]));
  CHECK(xlsSemKeyNodeScalars(&batched,&nodes[n]));
  CHECK(separate.Size==batched.Size && !memcmp(separate.Data,batched.Data,batched.Size));
  xrtStrBufFree(&separate);
  xrtStrBufFree(&batched);
 }
 xstrbuf limited={.Size=XLS_SEM_KEY_BYTES};
 CHECK(!xlsSemKeyNodeScalars(&limited,&nodes[1]) && limited.Size==XLS_SEM_KEY_BYTES);
 xstrbuf failed={0};
 faultActive=1;faultAt=1;faultSeen=faultDenied=0;
 int okay=xlsSemKeyNodeScalars(&failed,&nodes[1]);
 faultActive=0;
 CHECK(!okay && faultDenied==1 && failed.Size==0);
 xrtStrBufFree(&failed);
 return 1;
}
static int lexicalShape(void)
{
 XL6_AstNode* root=node(XL6_AST_MODULE,"root");CHECK(root);
 root->childCount=root->childCapacity=80;root->children=xrtCalloc(80,sizeof(*root->children));CHECK(root->children);
 root->inferredType=node(XL6_AST_TYPE,"int");CHECK(root->inferredType);
 for(size_t i=0;i<80;++i){root->children[i]=node(XL6_AST_TYPE,"string");CHECK(root->children[i]);}
 xstrbuf ordinary={0},key={0};xarray raw={0};CHECK(xrtArrayInit(&raw,sizeof(xls_sem_raw)));
 CHECK(xlsSemKeyNode(&ordinary,root,0,0) && xlsSemKeyNodeRaw(&key,root,&raw));
 CHECK(raw.Count==81 && ordinary.Size==key.Size && !memcmp(ordinary.Data,key.Data,key.Size));
 CHECK(xlsSemSameShape(root,&raw,&key));
 /* Deterministic same-address mutation:the pointer/shape still match. This
  * must decline even if malloc never happens to reuse a freed text address. */
 char* address=root->children[37]->text;memcpy(address,"cbytes",7);
 CHECK(root->children[37]->text==address && !xlsSemSameShape(root,&raw,&key));
 memcpy(address,"string",7);CHECK(xlsSemSameShape(root,&raw,&key));
 CHECK(xrtStrBufReserve(&key,key.Capacity+8192) && xlsSemSameShape(root,&raw,&key));
 xls_sem_raw* item=xrtArrayGet(&raw,38);size_t offset=item->textOffset,length=item->textSize;
 item->textOffset=SIZE_MAX;CHECK(!xlsSemSameShape(root,&raw,&key));item->textOffset=offset;
 item->textSize=SIZE_MAX;CHECK(!xlsSemSameShape(root,&raw,&key));item->textSize=length;
 CHECK(xlsSemSameShape(root,&raw,&key));
 xrtArrayUnit(&raw);xrtStrBufFree(&ordinary);xrtStrBufFree(&key);xl6AstFree(root);return 1;
}
static int init(fixture* f)
{
 memset(f,0,sizeof(*f));f->function=node(XL6_AST_FUNC,"work");CHECK(f->function);
 XL6_AstNode* body=node(XL6_AST_BLOCK,NULL);CHECK(body);f->rawType=node(XL6_AST_TYPE,"int");CHECK(f->rawType);
 f->function->children=xrtCalloc(2,sizeof(XL6_AstNode*));CHECK(f->function->children);
 f->function->children[0]=body;f->function->childCount=1;f->function->childCapacity=2;
 body->children=xrtCalloc(1,sizeof(XL6_AstNode*));CHECK(body->children);body->children[0]=f->rawType;body->childCount=body->childCapacity=1;
 f->function->inferredType=node(XL6_AST_TYPE,"int");f->function->semanticDeclaredType=node(XL6_AST_TYPE,"int");
 CHECK(f->function->inferredType && f->function->semanticDeclaredType);
 f->function->inferredType->inferredType=node(XL6_AST_TYPE,"bool");CHECK(f->function->inferredType->inferredType);
 f->unit=xrtCalloc(1,sizeof(*f->unit));CHECK(f->unit);xrtAtomic32Init(&f->unit->references,1);
 xarray raw={0};CHECK(xrtArrayInit(&raw,sizeof(xls_sem_raw)));CHECK(xlsSemRawNodes(f->function,&raw,0));
 size_t owned=0;xls_sem_function_scratch scratch={0};
 int captured=xlsSemCaptureFacts(&raw,f->unit,1024u*1024u,&owned,1,&scratch);
 xlsSemFunctionScratchReset(&scratch,0);CHECK(captured);
 f->unit->bytes=sizeof(*f->unit)+owned;xrtArrayUnit(&raw);
 /* Model the real post-capture writers before taking final deltas. */
 f->function->semanticRegionId=11;f->function->semanticScopeDepth=1;
 body->semanticRegionId=12;body->semanticScopeDepth=2;
 f->rawType->semanticRegionId=12;f->rawType->semanticScopeDepth=2;
 f->rawType->semanticTypeId=6;f->rawType->semanticTypeAbiId=61;
 f->function->inferredType->semanticTypeId=4;f->function->inferredType->semanticTypeAbiId=41;
 f->function->inferredType->inferredType->semanticTypeId=5;
 f->function->semanticDeclaredType->semanticTypeId=6;f->function->semanticDeclaredType->semanticTypeAbiId=61;
 return 1;
}
static void drop(fixture* f){xlsSemUnitRelease(f->unit);xl6AstFree(f->function);}
static xls_sem_ir_receipt* receipt(fixture* f,const xls_sem_ir_receipt* previous,size_t budget)
{int readOnly=0;tracking=1;xls_sem_ir_receipt* result=xlsSemIrReceipt(f->function,f->unit,previous,budget,&readOnly);tracking=0;return result;}
static void mutate(XL6_AstNode* n,unsigned field)
{
 switch(field){
 case 0:n->flags^=1u;break;case 1:++n->semanticTypeId;break;case 2:n->semanticTypeAbiId^=UINT64_C(0x8000000000000001);break;
 case 3:++n->semanticSymbolId;break;case 4:++n->semanticDeclaredSymbolId;break;case 5:++n->semanticTargetSymbolId;break;
 case 6:++n->semanticCompoundOperatorSymbolId;break;case 7:++n->semanticCallKind;break;case 8:++n->semanticLvalueKind;break;
 case 9:++n->semanticOwnership;break;case 10:++n->semanticExitKind;break;case 11:++n->semanticScopeDepth;break;
 case 12:++n->semanticTargetScopeDepth;break;case 13:++n->semanticRegionId;break;case 14:++n->semanticTargetRegionId;break;
 case 15:++n->semanticReceiverSymbolId;break;case 16:++n->compiledPackageError;break;case 17:++n->compiledPackageRoot;break;
 }
}
static int equalKey(const XL6_AstNode* n,const xstrbuf* before,int equal)
{
 xstrbuf key={0};CHECK(xlsFrontendIrAstKey(&key,n,XLS_IR_KEY_EXACT));
 CHECK((key.Size==before->Size && !memcmp(key.Data,before->Data,key.Size))==equal);xrtStrBufFree(&key);return 1;
}
static int shiftedKeys(void)
{
 fixture f;CHECK(init(&f));
 f.unit->symbols=(xls_sem_symbol_span){100,105,10,1};
 xls_sem_fact* fact=xrtArrayGet(&f.unit->facts,0);
 XL6_AstNode* n=f.function;
 fact->symbol=n->semanticSymbolId=100;
 fact->declared=n->semanticDeclaredSymbolId=101;
 fact->target=n->semanticTargetSymbolId=102;
 fact->compound=n->semanticCompoundOperatorSymbolId=103;
 fact->receiver=n->semanticReceiverSymbolId=104;
 n->flags=3;n->semanticTypeId=12;n->semanticTypeAbiId=UINT64_MAX;
 n->compiledPackageError=1;n->compiledPackageRoot=-1;
 xls_sem_ir_receipt* base=receipt(&f,NULL,8192);CHECK(base);
 n->semanticSymbolId=101;n->semanticDeclaredSymbolId=102;n->semanticTargetSymbolId=103;
 n->semanticCompoundOperatorSymbolId=104;n->semanticReceiverSymbolId=105;
 xls_sem_ir_receipt* shifted=receipt(&f,base,8192);CHECK(shifted && shifted!=base);
 CHECK(xlsIrShiftDeltas(f.unit,base,shifted,100,101));
 CHECK(xlsIrShiftDeltas(f.unit,shifted,base,101,100));
 CHECK(!xlsIrShiftDeltas(f.unit,base,shifted,100,102));
 size_t bytes=shifted->data.Size;
 for(size_t cut=0;cut<bytes;++cut){
  shifted->data.Size=cut;CHECK(!xlsIrShiftDeltas(f.unit,base,shifted,100,101));
 }
 shifted->data.Size=bytes;
 XL6_AstNode* targets[]={n,n->inferredType,n->inferredType->inferredType,n->semanticDeclaredType,f.rawType};
 for(size_t i=0;i<sizeof(targets)/sizeof(*targets);++i){
  XL6_AstNode saved=*targets[i];
  for(unsigned field=0;field<XLS_SEM_IR_FIELDS;++field){
   mutate(targets[i],field);
   xls_sem_ir_receipt* other=receipt(&f,base,8192);
   CHECK(other && !xlsIrShiftDeltas(f.unit,base,other,100,101));
   xlsSemIrReceiptRelease(other);*targets[i]=saved;
  }
  targets[i]->compiledPackageLink="changed";
  xls_sem_ir_receipt* other=receipt(&f,base,8192);
  CHECK(other && !xlsIrShiftDeltas(f.unit,base,other,100,101));
  xlsSemIrReceiptRelease(other);*targets[i]=saved;
 }
 n->semanticSymbolId=85;n->semanticDeclaredSymbolId=86;n->semanticTargetSymbolId=87;
 n->semanticCompoundOperatorSymbolId=88;n->semanticReceiverSymbolId=89;
 xls_sem_ir_receipt* earlier=receipt(&f,shifted,8192);
 CHECK(earlier && xlsIrShiftDeltas(f.unit,shifted,earlier,101,85));
 CHECK(xlsIrShiftDeltas(f.unit,earlier,shifted,85,101));
 xlsSemIrReceiptRelease(earlier);xlsSemIrReceiptRelease(shifted);xlsSemIrReceiptRelease(base);drop(&f);
 xarray old={0};xls_lexical_symbols now={.ready=1};
 CHECK(xrtArrayInit(&old,sizeof(xls_lexical_symbol)) && xrtArrayInit(&now.order,sizeof(xls_lexical_symbol)) &&
       xrtArrayInit(&now.sorted,sizeof(xls_lexical_symbol)));
 for(unsigned i=0;i<128;++i){
  xls_lexical_symbol a={227-i,i+1},b={228-i,i+1},sorted={101+i,128-i};
  CHECK(xrtArrayPush(&old,&a) && xrtArrayPush(&now.order,&b) && xrtArrayPush(&now.sorted,&sorted));
 }
 CHECK(xlsIrShiftOrder(&old,&now,100,101,128));
 CHECK(!xlsIrShiftOrder(&old,&now,100,101,127));
 xls_lexical_symbol* row=xrtArrayGet(&now.order,127);row->slot=4;
 CHECK(!xlsIrShiftOrder(&old,&now,100,101,128));row->slot=128;row->symbol=102;
 CHECK(!xlsIrShiftOrder(&old,&now,100,101,128));row->symbol=101;
 ((xls_lexical_symbol*)xrtArrayGet(&old,127))->symbol=101;
 CHECK(!xlsIrShiftOrder(&old,&now,100,101,128));
 xrtArrayUnit(&old);xlsLexicalSymbolsClear(&now);return 1;
}
static int fields(void)
{
 fixture f;CHECK(init(&f));xls_sem_ir_receipt* base=receipt(&f,NULL,1024u*1024u);CHECK(base && base->identity && base->nodes==3 && base->types==3);
 size_t retained=tracked;xstrbuf key={0};CHECK(xlsFrontendIrAstKey(&key,f.function,XLS_IR_KEY_EXACT));
 XL6_AstNode* targets[]={f.function,f.function->inferredType,f.function->inferredType->inferredType,f.function->semanticDeclaredType};
 for(size_t at=0;at<4;++at)for(unsigned field=0;field<XLS_SEM_IR_FIELDS;++field){
  XL6_AstNode saved=*targets[at];mutate(targets[at],field);xls_sem_ir_receipt* changed=receipt(&f,base,1024u*1024u);
  CHECK(changed && changed!=base && changed->identity!=base->identity);CHECK(equalKey(f.function,&key,0));
  xlsSemIrReceiptRelease(changed);*targets[at]=saved;CHECK(tracked==retained);
  faultActive=1;faultAt=SIZE_MAX;faultSeen=faultDenied=0;changed=receipt(&f,base,1024u*1024u);faultActive=0;
  CHECK(changed==base && !faultSeen && !faultDenied);xlsSemIrReceiptRelease(changed);CHECK(equalKey(f.function,&key,1));
 }
 for(size_t at=0;at<4;++at){
  char* old=targets[at]->compiledPackageLink;targets[at]->compiledPackageLink=xrtStrDup("other/package.xlp");CHECK(targets[at]->compiledPackageLink);
  xls_sem_ir_receipt* changed=receipt(&f,base,1024u*1024u);CHECK(changed && changed->identity!=base->identity);CHECK(equalKey(f.function,&key,0));
  xlsSemIrReceiptRelease(changed);xrtFree(targets[at]->compiledPackageLink);targets[at]->compiledPackageLink=old;CHECK(tracked==retained);
 }
 /* A late borrowed alias changes final type-edge execution fields. Read the
  * final graph by value,without assuming type/raw storage cannot alias. */
 XL6_AstNode* old=f.function->semanticDeclaredType;f.function->semanticDeclaredType=f.rawType;
 xls_sem_ir_receipt* aliased=receipt(&f,base,1024u*1024u);CHECK(aliased && aliased->identity!=base->identity);CHECK(equalKey(f.function,&key,0));
 f.function->semanticDeclaredType=old;xlsSemIrReceiptRelease(aliased);CHECK(tracked==retained);
 xrtStrBufFree(&key);xlsSemIrReceiptRelease(base);drop(&f);CHECK(!tracked && !overflow);return 1;
}
static int boundaries(void)
{
 fixture f;CHECK(init(&f));xls_sem_ir_receipt* base=receipt(&f,NULL,1024u*1024u);CHECK(base);size_t retained=tracked;
 CHECK(!receipt(&f,base,0));CHECK(!receipt(&f,base,sizeof(*base)));
 CHECK(!receipt(&f,base,sizeof(*base)+base->data.Size+xlsTypedInputIdentityOwnedBytes(base->identity)-1));
 XL6_AstSource source={0};source.completionQuery=1;XL6_AstSource* old=f.rawType->source;f.rawType->source=&source;
 CHECK(!receipt(&f,base,1024u*1024u));f.rawType->source=old;
 const char* cursor=f.unit->cursor.path;f.unit->cursor.path="projection";CHECK(!receipt(&f,base,1024u*1024u));f.unit->cursor.path=cursor;
 ++f.function->inferredType->childCount;CHECK(!receipt(&f,base,1024u*1024u));--f.function->inferredType->childCount;
 XL6_AstNode* extra=node(XL6_AST_BLOCK,NULL);CHECK(extra);f.function->children[1]=extra;++f.function->childCount;
 CHECK(!receipt(&f,base,1024u*1024u));--f.function->childCount;xl6AstFree(extra);f.function->children[1]=NULL;
 CHECK(tracked==retained);xlsSemIrReceiptRelease(base);drop(&f);CHECK(!tracked);return 1;
}
static int faults(void)
{
 fixture f;CHECK(init(&f));faultActive=1;faultAt=SIZE_MAX;faultSeen=faultDenied=0;
 xls_sem_ir_receipt* okay=receipt(&f,NULL,1024u*1024u);faultActive=0;CHECK(okay && faultSeen>=3);
 size_t points=faultSeen;xlsSemIrReceiptRelease(okay);CHECK(!tracked);
 for(size_t at=1;at<=points;++at){
  faultActive=1;faultAt=at;faultSeen=faultDenied=0;okay=receipt(&f,NULL,1024u*1024u);faultActive=0;
  CHECK(!okay && faultDenied==1);CHECK(!tracked && !overflow);
 }
 drop(&f);return 1;
}
static xls_sem_memo* makeMemo(fixture* f,XL6_AstNode** output)
{
 XL6_AstNode* root=node(XL6_AST_MODULE,NULL);CHECK(root);
 root->children=xrtCalloc(1,sizeof(XL6_AstNode*));CHECK(root->children);
 root->children[0]=f->function;root->childCount=root->childCapacity=1;*output=root;
 xls_sem_memo* memo=xrtCalloc(1,sizeof(*memo));CHECK(memo);xrtAtomic32Init(&memo->references,1);
 CHECK(xrtArrayInit(&memo->entries,sizeof(xls_sem_entry)) && xrtArrayResize(&memo->entries,1));
 ((xls_sem_entry*)memo->entries.Data)[0].unit=xlsSemUnitRetain(f->unit);return memo;
}
static int differentUnits(void)
{
 fixture a,b;CHECK(init(&a) && init(&b));XL6_AstNode *aroot,*broot;
 xls_sem_memo* before=makeMemo(&a,&aroot);CHECK(before);
 xls_sem_memo* after=makeMemo(&b,&broot);CHECK(after);
 xrtFree(b.function->text);b.function->text=xrtStrDup("other");CHECK(b.function->text);
 tracking=1;xlsSemIrFinalizeMemo(before,aroot,NULL,1024u*1024u);
 xlsSemIrFinalizeMemo(after,broot,before,1024u*1024u);tracking=0;
 xls_sem_ir_receipt* x=((xls_sem_entry*)before->entries.Data)[0].finalInput;
 xls_sem_ir_receipt* y=((xls_sem_entry*)after->entries.Data)[0].finalInput;CHECK(x && y);
 CHECK(x->data.Size==y->data.Size && !memcmp(x->data.Data,y->data.Data,x->data.Size));
 CHECK(x->identity!=y->identity);
 xstrbuf key={0};CHECK(xlsFrontendIrAstKey(&key,a.function,XLS_IR_KEY_EXACT));
 CHECK(equalKey(b.function,&key,0));xrtStrBufFree(&key);
 xlsFrontendSemMemoDestroy(before);xlsFrontendSemMemoDestroy(after);
 xl6AstFree(aroot);xl6AstFree(broot);a.function=b.function=NULL;drop(&a);drop(&b);
 CHECK(!tracked);return 1;
}
static int stopNow(void* ignored){(void)ignored;return 1;}
static int cancellation(void)
{
 fixture f;CHECK(init(&f));xls_frontend_cancel_scope cancel;
 xlsFrontendCancelBegin(&cancel,stopNow,NULL);
 xls_sem_ir_writer writer={.limit=1024u*1024u,.visits=63};
 CHECK(!xlsSemIrNodes(&writer,f.function,f.unit,0));CHECK(writer.visits==64);
 CHECK(xlsFrontendCancelObserved() && !writer.data.Size);
 CHECK(!receipt(&f,NULL,1024u*1024u));
 xls_frontend_cancel_work work;xlsFrontendCancelEnd(&cancel,&work);
 CHECK(work.cancelled && work.predicateCalls==1);xrtStrBufFree(&writer.data);drop(&f);return 1;
}
static int owners(void)
{
 fixture f;CHECK(init(&f));XL6_AstNode* root=node(XL6_AST_MODULE,NULL);CHECK(root);
 root->children=xrtCalloc(1,sizeof(XL6_AstNode*));CHECK(root->children);root->children[0]=f.function;root->childCount=root->childCapacity=1;
 xls_sem_memo* memo=xrtCalloc(1,sizeof(*memo));CHECK(memo);xrtAtomic32Init(&memo->references,1);
 CHECK(xrtArrayInit(&memo->entries,sizeof(xls_sem_entry)) && xrtArrayResize(&memo->entries,1));
 ((xls_sem_entry*)memo->entries.Data)[0].unit=xlsSemUnitRetain(f.unit);
 xlsSemIrFinalizeMemo(memo,root,NULL,1024u*1024u);CHECK(((xls_sem_entry*)memo->entries.Data)[0].finalInput);
 xls_typed_module* input=xlsTypedModuleTake(root);CHECK(input);CHECK(!xlsFrontendSemMemoIrIdentity(memo,input,0));
 CHECK(xlsFrontendSemMemoBindIrInput(memo,input));xls_typed_input_identity* id=xlsFrontendSemMemoIrIdentity(memo,input,0);CHECK(id);
 CHECK(!xlsFrontendSemMemoIrIdentity(memo,input,1));CHECK(xlsFrontendSemMemoBindIrInput(memo,input));
 xls_typed_input_identity* held=xlsTypedInputIdentityRetain(id);
 xlsTypedModuleRelease(input);f.function=NULL;
 XL6_AstNode* otherRoot=node(XL6_AST_MODULE,NULL);CHECK(otherRoot);input=xlsTypedModuleTake(otherRoot);CHECK(input);
 /* Simulate a recycled root address in the private record: the independently
  * retained owner token must still reject rebinding and identity access. */
 memo->finalizedRoot=otherRoot;CHECK(!xlsFrontendSemMemoBindIrInput(memo,input));CHECK(!xlsFrontendSemMemoIrIdentity(memo,input,0));
 xlsTypedModuleRelease(input);xlsFrontendSemMemoDestroy(memo);CHECK(held);
 xls_typed_input_identity* other=xlsTypedInputIdentityCreate();CHECK(other && other!=held);
 xlsTypedInputIdentityRelease(other);xlsTypedInputIdentityRelease(held);xlsSemUnitRelease(f.unit);return 1;
}
typedef struct entity_observations {size_t calls,positive,negative,zero;int bad,symbolMiss,receiverMiss;} entity_observations;
static void observeEntity(void* user,XL6_SymbolId symbol,uint64_t identity)
{
 entity_observations* o=user;++o->calls;
 if(!symbol){++o->zero;if(identity)o->bad=1;}
 else if(identity)++o->positive;else ++o->negative;
 if(symbol==UINT32_MAX && !identity)o->symbolMiss=1;
 if(symbol==UINT32_MAX-1 && !identity)o->receiverMiss=1;
}
static int observations(void)
{
 char *directory=xrtPathAbs("."),*entry=xrtPathAbs("final-input-observer.xl"),*project=xrtPathAbs("final-input-observer.xlp");
 CHECK(directory && entry && project);
 const char* members[]={entry};
 xls_context_spec spec={.kind=XLS_CONTEXT_PROJECT,.project=project,.configuration="debug",
  .entry=entry,.directory=directory,.analysisProfile="final-input-observer",.targetKind="exe"};
 spec.lists[XLS_CONTEXT_MEMBERS]=(xls_context_strings){members,1};
 xls_context* context=xlsContextCreate(&spec,1024u*1024u,NULL);
 xls_module_store* store=xlsModuleStoreCreate(NULL);xls_entry_cache* cache=xlsEntryCacheCreate(8u*1024u*1024u);
 CHECK(context && store && cache);
 const char* source="func callee(int value) as int\n return value+1\nend\nfunc caller(int value) as int\n if value>0 then\n return callee(value)\n end\n return value\nend\nfunc main(...) as int\n return caller(1)\nend\n";
 xls_semantic_input input={entry,source,strlen(source)};char error[256];
 xls_module_scope scope;xlsModuleScopeBegin(&scope,store);
 xls_semantic_check* check=xlsSemanticCheckCreateCachedInContext(context,cache,entry,&input,1,1,NULL,NULL,NULL,NULL,error,sizeof(error));
 xlsModuleScopeEnd(&scope);CHECK(check && xlsSemanticCheckInfo(check).accepted);
 const xls_entity_view* view=xlsSemanticIndexEntities(xlsSemanticCheckTypedIndex(check));CHECK(view);
 const XL6_AstNode* root=xlsSemanticCheckAst(check);const XL6_AstNode* function=NULL;
 for(size_t i=0;i<root->childCount;++i){const XL6_AstNode* n=root->children[i];if(n->kind==XL6_AST_FUNC && n->childCount && n->children[0]->text && !strcmp(n->children[0]->text,"caller"))function=n;}
 CHECK(function);
 xls_lexical_symbols symbols={0};CHECK(xlsLexicalSymbolsBuild(&symbols,function,XLS_LEXICAL_SYMBOL_BYTES));
 xstrbuf plain={0},observed={0},after={0};entity_observations o={0};
 CHECK(xlsFrontendIrAstKeyEntities(&plain,function,&symbols,view));
 CHECK(xlsFrontendIrAstKeyEntitiesObserved(&observed,function,&symbols,view,observeEntity,&o));
 CHECK(o.calls && o.zero && o.positive && !o.bad && plain.Size==observed.Size && !memcmp(plain.Data,observed.Data,plain.Size));
 size_t calls=o.calls;CHECK(!xlsActiveIrKeyObserver);
 CHECK(xlsFrontendIrAstKeyEntities(&after,function,&symbols,view));CHECK(o.calls==calls);
 CHECK(after.Size==plain.Size && !memcmp(after.Data,plain.Data,plain.Size));
 xrtStrBufFree(&plain);xrtStrBufFree(&observed);xrtStrBufFree(&after);xlsLexicalSymbolsClear(&symbols);
 XL6_AstNode* copy=xlsAstClone(function,NULL,NULL);CHECK(copy);
 xl6AstFree(copy->inferredType);copy->inferredType=node(XL6_AST_TYPE,"int");CHECK(copy->inferredType);
 copy->inferredType->semanticSymbolId=UINT32_MAX;
 copy->inferredType->semanticReceiverSymbolId=UINT32_MAX-1;
 CHECK(xlsLexicalSymbolsBuild(&symbols,copy,XLS_LEXICAL_SYMBOL_BYTES));o=(entity_observations){0};
 CHECK(xlsFrontendIrAstKeyEntities(&plain,copy,&symbols,view));
 CHECK(xlsFrontendIrAstKeyEntitiesObserved(&observed,copy,&symbols,view,observeEntity,&o));
 CHECK(o.negative>=2 && o.symbolMiss && o.receiverMiss && !o.bad);
 CHECK(plain.Size==observed.Size && !memcmp(plain.Data,observed.Data,plain.Size));
 entity_observations dependencies={0};
 CHECK(xlsFrontendIrAstKeyEntityDependencies(&after,copy,&symbols,view,observeEntity,&dependencies));
 CHECK(after.Size==plain.Size && !memcmp(after.Data,plain.Data,plain.Size));
 CHECK(!dependencies.zero && !dependencies.bad && dependencies.symbolMiss && dependencies.receiverMiss &&
       dependencies.positive && dependencies.calls<o.calls);
 xls_ir_key_paths paths={.entities=view,.observe=observeEntity,.observerUser=&dependencies,.dependenciesOnly=1};
 XL6_SymbolId present=function->semanticDeclaredSymbolId,missing=present^UINT32_C(0x80000000);
 uint64_t identity=xlsEntityViewSymbol(view,present);
 CHECK(identity && missing && !xlsEntityViewSymbol(view,missing));
 calls=dependencies.calls;
 CHECK(xlsIrKeyEntity(&paths,present)==identity && xlsIrKeyEntity(&paths,present)==identity && dependencies.calls==calls+1);
 CHECK(!xlsIrKeyEntity(&paths,missing) && !xlsIrKeyEntity(&paths,missing) && dependencies.calls==calls+2);
 CHECK(xlsIrKeyEntity(&paths,present)==identity && dependencies.calls==calls+3);
 CHECK(!xlsFrontendIrAstKeyEntitiesObserved(&after,copy,NULL,view,observeEntity,&o));CHECK(!xlsActiveIrKeyObserver);
 xrtStrBufFree(&plain);xrtStrBufFree(&observed);xrtStrBufFree(&after);xlsLexicalSymbolsClear(&symbols);xl6AstFree(copy);
 xlsSemanticCheckDestroy(check);xlsEntryCacheDestroy(cache);xlsModuleStoreRelease(store);xlsContextRelease(context);
 xrtFree(directory);xrtFree(entry);xrtFree(project);return 1;
}
static int scratchRetention(void)
{
    xls_sem_function_scratch scratch={0};
    const size_t retain=64u*1024u;
    const XL6_AstNode* type=NULL;
    XL6_AstNode** slot=NULL;
    CHECK(xrtStrBufAppend(&scratch.state,(xstrview){"state",5}));
    CHECK(xrtStrBufReserve(&scratch.after,retain+1));
    CHECK(xrtArrayInit(&scratch.raw,sizeof(xls_sem_raw)));
    CHECK(xrtArrayReserve(&scratch.raw,retain/sizeof(xls_sem_raw)+1));
    CHECK(xrtArrayInit(&scratch.types,sizeof(type)) && xrtArrayPush(&scratch.types,&type));
    CHECK(xrtArrayInit(&scratch.slots,sizeof(slot)) && xrtArrayPush(&scratch.slots,&slot));
    char* state=scratch.state.Data;
    bytes types=scratch.types.Data,slots=scratch.slots.Data;
    xlsSemFunctionScratchReset(&scratch,retain);
    CHECK(scratch.state.Data==state && !scratch.state.Size && !*scratch.state.Data);
    CHECK(!scratch.after.Data && !scratch.raw.Data);
    CHECK(scratch.types.Data==types && !scratch.types.Count);
    CHECK(scratch.slots.Data==slots && !scratch.slots.Count);
    CHECK(xrtStrBufAppend(&scratch.state,(xstrview){"new",3}));
    CHECK(scratch.state.Data==state && !strcmp(scratch.state.Data,"new"));
    xlsSemFunctionScratchReset(&scratch,0);
    CHECK(!scratch.state.Data && !scratch.types.Data && !scratch.slots.Data);
    return 1;
}
static int replayScratch(void)
{
    xls_sem_function_scratch scratch={0};
    xls_sem_unit unit={.symbols={.start=10,.end=12,.floor=8,.local=1}};
    xls_sem_entry entry={.unit=&unit};
    xls_sem_moves moves={0};
    xls_sem_cursor cursor={0};
    XL6_AstNode function={.kind=XL6_AST_FUNC},first={.kind=XL6_AST_NAME},second={.kind=XL6_AST_NAME};
    XL6_AstNode* inferred=node(XL6_AST_TYPE,"int");
    xarray nodes={0},positions={0};
    xmap sources={0};
    CHECK(inferred && xrtArrayInit(&unit.facts,sizeof(xls_sem_fact)) && xrtArrayResize(&unit.facts,2));
    CHECK(xrtArrayInit(&nodes,sizeof(xls_sem_raw)) && xrtArrayPush(&nodes,&(xls_sem_raw){.node=&first}) &&
        xrtArrayPush(&nodes,&(xls_sem_raw){.node=&second}));
    xls_sem_fact* facts=(xls_sem_fact*)unit.facts.Data;
    facts[0]=(xls_sem_fact){.symbol=10,.inferred=inferred,.packageLink="package"};
    facts[1]=(xls_sem_fact){.symbol=11,.declaredType=inferred};
    CHECK(xlsSemApplyFacts(&entry,&nodes,&moves,&sources,&positions,&function,&cursor,20,1,&scratch));
    CHECK(first.semanticSymbolId==20 && second.semanticSymbolId==21 && first.inferredType &&
        first.inferredType!=inferred && second.semanticDeclaredType && second.semanticDeclaredType!=inferred &&
        first.compiledPackageLink && first.compiledPackageLink!=facts[0].packageLink &&
        !strcmp(first.compiledPackageLink,"package"));
    bytes stage=scratch.staged.Data,types=scratch.types.Data,slots=scratch.slots.Data;
    CHECK(stage && types && slots);
    for(unsigned pass=0;pass<3;++pass){
        CHECK(xlsSemApplyFacts(&entry,&nodes,&moves,&sources,&positions,&function,&cursor,20,1,&scratch));
        CHECK(scratch.staged.Data==stage && scratch.types.Data==types && scratch.slots.Data==slots &&
            !scratch.staged.Count && !scratch.types.Count && !scratch.slots.Count);
    }

    /* A late symbol refusal must discard the privately cloned values while
     * preserving the current tree and the borrowed baseline. */
    XL6_AstNode* priorType=first.inferredType;
    char* priorLink=first.compiledPackageLink;
    facts[1].symbol=12;
    CHECK(!xlsSemApplyFacts(&entry,&nodes,&moves,&sources,&positions,&function,&cursor,24,1,&scratch));
    CHECK(first.inferredType==priorType && first.compiledPackageLink==priorLink && first.semanticSymbolId==20 &&
        second.semanticSymbolId==21 && facts[0].inferred==inferred && !scratch.staged.Count);
    facts[1].symbol=11;
    CHECK(xlsSemApplyFacts(&entry,&nodes,&moves,&sources,&positions,&function,&cursor,24,1,&scratch));
    CHECK(first.semanticSymbolId==24 && second.semanticSymbolId==25 && !strcmp(first.inferredType->text,"int"));
    xl6AstFree(first.inferredType);xl6AstFree(second.semanticDeclaredType);xl6AstFree(inferred);
    xrtFree(first.compiledPackageLink);xrtArrayUnit(&unit.facts);xrtArrayUnit(&nodes);xrtArrayUnit(&positions);
    xlsSemFunctionScratchReset(&scratch,0);
    return 1;
}
int main(void)
{
 fixture warm;int readOnly=0;if(!init(&warm))return 1;xls_sem_ir_receipt* r=xlsSemIrReceipt(warm.function,warm.unit,NULL,1024u*1024u,&readOnly);if(!r)return 1;xlsSemIrReceiptRelease(r);drop(&warm);
 if(!pathKeys() || !irKeyWrites() || !scalarKeys() || !lexicalShape() || !fields() || !shiftedKeys() || !boundaries() || !faults() || !differentUnits() || !cancellation() || !owners() || !observations() || !scratchRetention() || !replayScratch())return 1;
 if(tracked || overflow){fputs("final input fixture leaked tracked component storage\n",stderr);return 1;}
 printf("analysis_semantic_final_input_test passed: %u checks; final typed deltas,all18scalar fields/package links,nested type trees,late alias effects,COW/no hot allocations,bounds,real allocation failures,independent owner binding\n",checks);return 0;
}
#else
int main(void){puts("analysis_semantic_final_input_test passed: legacy cohort retains its original semantic path");return 0;}
#endif
