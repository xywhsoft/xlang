/* Project inferred variable declarations from a checked, immutable index. */
#include "analysis/index_segments.h"

static int hintPositionBefore(xls_position a,xls_position b)
{return a.line<b.line || (a.line==b.line && a.character<b.character);}

static int appendTypeHint(xvalue* hints,xls_position at,const char* type,size_t length)
{
 char label[8194];
 label[0]=':';label[1]=' ';
 memcpy(label+2,type,length);
 xvalue *hint=xrtValueObject(),*pos=xrtValueObject();
 xvalue *line=xrtValueInt((int64)at.line),*column=xrtValueInt((int64)at.character);
 xvalue *text=xrtValueString((xstrview){label,length+2}),*kind=xrtValueInt(1);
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
  for(size_t i=segment.first;i<covered && i+1<count;++i){
   if(i%256==0 && cancelled(job))goto failed;
   xls_index_point_fact row,type;
   if(!xlsSemanticIndexPointFact(index,i,&row))goto failed;
   const xls_index_fact* var=&row.fact;
   if(row.kind!=XLS_INDEX_POINT_VAR_DECL || !var->declaredSymbol || var->selectionSource!=source+1 ||
      !var->selectionRange.known || !var->canonical || !*var->canonical ||
      var->selectionRange.endLine<=0 || (size_t)(var->selectionRange.endLine-1)<begin.line ||
      (size_t)(var->selectionRange.endLine-1)>end.line)continue;
   /* The first lexical child is the declared type. Check the actual source
      spelling, since the finalized type fact contains the inferred type. */
   if(!xlsSemanticIndexPointFact(index,i+1,&type))goto failed;
   const xls_index_range* token=&type.fact.tokenRange;
   if(type.kind!=XLS_INDEX_POINT_TYPE || type.fact.parent!=var->id || type.fact.source!=source+1 ||
      !token->known || token->endOffset>input.size || token->startOffset>token->endOffset ||
      token->endOffset-token->startOffset!=4 || memcmp(input.text+token->startOffset,"auto",4))continue;
   if(!strcmp(var->canonical,"auto"))continue;
   if(!text){
    text=xlsSemanticCheckRetainSourceText(job->check,source,&bom);
    if(!text)text=xlsTextCreate(input.text,input.size,input.size,NULL);
    if(!text)goto failed;
   }
   xls_position at;
   size_t offset=var->selectionRange.endOffset;
   if(offset>input.size || !xlsTextPosition(text,offset+bom,&at))goto failed;
   if(!bom && job->prefix && !at.line)++at.character;
   if(hintPositionBefore(at,begin) || !hintPositionBefore(at,end))continue;
   size_t length=strlen(var->canonical);
   /* Even if every byte is JSON escaped, stay well below the transport limit. */
   if(length>8192 || length*6+128>budget || !appendTypeHint(hints,at,var->canonical,length))goto failed;
   budget-=length*6+128;
  }
 }
 if(covered!=count)goto failed;
 xlsTextRelease(text);
 return hints;
failed:
 xlsTextRelease(text);xrtValueRelease(hints);return NULL;
}
