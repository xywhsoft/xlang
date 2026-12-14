/* Project inferred types and positional literal names from a checked, immutable index. */
#include "analysis/index_segments.h"
#include "analysis/declaration.h"
#include "analysis/index_inlay.h"

static int hintPositionBefore(xls_position a,xls_position b)
{return a.line<b.line || (a.line==b.line && a.character<b.character);}

static int appendInlayHint(xvalue* hints,xls_position at,const char* value,size_t length,int parameter)
{
 char label[8194];
 if(parameter){memcpy(label,value,length);label[length]=':';label[length+1]=' ';}
 else{label[0]=':';label[1]=' ';memcpy(label+2,value,length);}
 xvalue *hint=xrtValueObject(),*pos=xrtValueObject();
 xvalue *line=xrtValueInt((int64)at.line),*column=xrtValueInt((int64)at.character);
 xvalue *text=xrtValueString((xstrview){label,length+2}),*kind=xrtValueInt(parameter ? 2 : 1);
 int okay=hint && pos && line && column && text && kind &&
  xrtValueObjectSet(pos,xrtStrView("line"),line) &&
  xrtValueObjectSet(pos,xrtStrView("character"),column) &&
  xrtValueObjectSet(hint,xrtStrView("position"),pos) &&
  xrtValueObjectSet(hint,xrtStrView("label"),text) &&
  xrtValueObjectSet(hint,xrtStrView("kind"),kind) && xrtValueArrayAppend(hints,hint);
 xrtValueRelease(kind);xrtValueRelease(text);xrtValueRelease(column);xrtValueRelease(line);
 xrtValueRelease(pos);xrtValueRelease(hint);
 return okay;
}

static xvalue* typeHints(xide_semantic_token_job* job,size_t source)
{
 const xls_semantic_index* index=xlsSemanticCheckTypedIndex(job->check);
 xls_input_source input;
 if(!index || !xlsSemanticCheckSource(job->check,source,&input) || !(input.kind&1))return NULL;
 const xide_token_range* range=&job->request.range;
 xls_position begin={(size_t)range->startLine,(size_t)range->startCharacter};
 xls_position end={(size_t)range->endLine,(size_t)range->endCharacter};
 xvalue* hints=xrtValueArray();
 if(!hints || !hintPositionBefore(begin,end))return hints;
 size_t bom=0;
 size_t slots=xlsSemanticIndexSegmentCount(index);
 xls_text* text=NULL;
 xls_inlay_parameters* parameters=NULL;
 size_t count=xlsSemanticIndexCount(index),budget=1024u*1024u;
 size_t covered=0;
 for(size_t slot=0;slot<(slots ? slots : 1);++slot){
  xls_index_segment segment={.count=count};
  if(cancelled(job) || (slots && !xlsSemanticIndexSegment(index,slot,&segment)))goto failed;
  if(!segment.count)continue;
  if(segment.first!=covered || segment.count>count-covered)goto failed;
  covered+=segment.count;
  if(segment.reusable){
   if(segment.source!=source+1)continue;
   /* The root's lines bound the verified subtree only if its lexical byte
      range encloses every mapped range. Exact UTF-16 filtering stays below. */
   xls_index_fact root;
   if(!xlsSemanticIndexFact(index,segment.first,&root))goto failed;
   const xls_index_range* extent=&root.range;
   if(root.source==segment.source && extent->known && extent->startLine>0 &&
      extent->endLine>=extent->startLine && extent->startOffset<=segment.proofFirst &&
      extent->endOffset>=segment.proofEnd &&
      ((size_t)(extent->endLine-1)<begin.line || (size_t)(extent->startLine-1)>end.line))continue;
  }
  for(size_t i=segment.first;i<covered;++i){
   if(i%256==0 && cancelled(job))goto failed;
   xls_index_point_fact row;
   if(!xlsSemanticIndexPointFact(index,i,&row))goto failed;
   const xls_index_fact* var=&row.fact;
   int parameter=row.kind==XLS_INDEX_POINT_OTHER && var->kind && !strcmp(var->kind,"arg");
   size_t offset;
   if(parameter){
    const xls_index_range* arg=&var->range;
    if(var->source!=source+1 || !arg->known || arg->startLine<=0 ||
       (size_t)(arg->startLine-1)<begin.line || (size_t)(arg->startLine-1)>end.line)continue;
    offset=arg->startOffset;
   }else{
    if((row.kind!=XLS_INDEX_POINT_VAR_DECL && row.kind!=XLS_INDEX_POINT_NAME) ||
       !var->declaredSymbol || !var->canonical || !*var->canonical || !strcmp(var->canonical,"auto"))continue;
    const xls_index_range* anchor=row.kind==XLS_INDEX_POINT_NAME ? &var->tokenRange : &var->selectionRange;
    if((row.kind==XLS_INDEX_POINT_NAME ? var->source : var->selectionSource)!=source+1 ||
       !anchor->known || anchor->endLine<=0 || (size_t)(anchor->endLine-1)<begin.line ||
       (size_t)(anchor->endLine-1)>end.line)continue;
    xls_index_fact spelling;
    if(row.kind==XLS_INDEX_POINT_NAME){
     /* The declaration projection proves membership in the left-hand name
        list of a multi-result binding. References and assignments do not. */
     xls_declaration_fact decl;
     if(!xlsSemanticIndexDeclarationFact(index,i,&decl))goto failed;
     if(decl.shape.kind!=XLS_DECL_VARIABLE || !decl.declarationNode ||
        decl.declarationNode>=var->id || decl.nameNode!=var->id)continue;
     if(!xlsSemanticIndexFact(index,decl.declarationNode-1,&spelling))goto failed;
    }else{
     /* The first lexical child still points at the written type, even
        though the check has replaced its semantic type with the result. */
     xls_index_point_fact type;
     if(i+1>=count || !xlsSemanticIndexPointFact(index,i+1,&type))goto failed;
     if(type.kind!=XLS_INDEX_POINT_TYPE || type.fact.parent!=var->id)continue;
     spelling=type.fact;
    }
    const xls_index_range* token=&spelling.tokenRange;
    if(spelling.source!=source+1 || !token->known || token->endOffset>input.size ||
       token->startOffset>token->endOffset || token->endOffset-token->startOffset!=4 ||
       memcmp(input.text+token->startOffset,"auto",4))continue;
    offset=anchor->endOffset;
   }
   if(!text){
    text=xlsSemanticCheckRetainSourceText(job->check,source,&bom);
    if(!text)text=xlsTextCreate(input.text,input.size,input.size,NULL);
    if(!text)goto failed;
   }
   xls_position at;
   if(offset>input.size || !xlsTextPosition(text,offset+bom,&at))goto failed;
   if(!bom && job->prefix && !at.line)++at.character;
   if(hintPositionBefore(at,begin) || !hintPositionBefore(at,end))continue;
   char* owned=NULL;
   const char* display=parameter ? xlsSemanticIndexParameterHint(index,i,&parameters,cancelled,job)
                                 : xlsSemanticIndexInlayType(index,i,&owned);
   if(!display)goto failed;
   if(!*display){xrtFree(owned);continue;}
   size_t length=strlen(display);
   /* Even if every byte is JSON escaped, stay well below the transport limit. */
   int okay=length<=8192 && length*6+128<=budget && appendInlayHint(hints,at,display,length,parameter);
   xrtFree(owned);
   if(!okay)goto failed;
   budget-=length*6+128;
  }
 }
 if(covered!=count)goto failed;
 xlsInlayParametersDestroy(parameters);xlsTextRelease(text);
 return hints;
failed:
 xlsInlayParametersDestroy(parameters);xlsTextRelease(text);xrtValueRelease(hints);return NULL;
}
