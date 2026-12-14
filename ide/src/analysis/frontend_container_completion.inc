/* The checker has no AST declarations for positional container calls. Only
 * the parameter labels and shapes live here. Admission, element types and
 * return types all come from the pinned semantic front end. */
static void xlsSemContainerMembers(XL6_SemContext* ctx,const XL6_AstNode* concrete,
    XL6_AstNode* query,xls_signature_scope* signature)
{
    static const char* const methods[]={
        "push","append","insert","remove","removeValue","pop","take","clear","capacity","reserve",
        "resize","trim","swap","contains","indexOf","reverse","trimTo","add","isDisjoint"
    };
    int typed=0;
    XL6_SemContainerKind kind=xl6SemContainerKindFromType(ctx,concrete,&typed);
    if(kind==XL6_SEM_CONTAINER_NONE || kind==XL6_SEM_CONTAINER_VAR)return;
    if(signature && (signature->data->site.namedEnd ||
       !xl6SemCallArgsArePositional(ctx,signature->call,"container method arguments must be positional")))return;
    XL6_CompletionQuery* q=ctx->completionQuery;
    XL6_AstNode integer={.kind=XL6_AST_TYPE,.text="int"},string={.kind=XL6_AST_TYPE,.text="string"};
    XL6_AstNode dynamic={.kind=XL6_AST_TYPE,.text="var"};
    const XL6_AstNode* item=typed ? xl6SemContainerItemType(ctx,concrete) : &dynamic;
    if(!item){q->error="cannot resolve container item type";return;}
    for(size_t i=0;i<sizeof(methods)/sizeof(*methods) && !q->error;++i){
        const char* name=methods[i];
        if(signature && !xl6TextEquals(signature->targetName,name))continue;
        if(!xl6SemContainerMethodSupported(kind,typed,name))continue;
        const XL6_AstNode *first=NULL,*second=NULL;
        char *one=NULL,*two=NULL;
        int optional=0;
        if(xl6TextEquals(name,"insert")){
            first=&integer;one="index";second=item;two="value";
        }else if(xl6TextEquals(name,"swap")){
            first=second=&integer;one="first";two="second";
        }else if(xl6TextEquals(name,"remove") || xl6TextEquals(name,"take")){
            if(kind==XL6_SEM_CONTAINER_SET){first=item;one="value";}
            else if(kind==XL6_SEM_CONTAINER_DICT){first=&string;one="key";}
            else if(kind==XL6_SEM_CONTAINER_LIST){first=&integer;one="key";}
            else{
                first=&integer;one="index";
                if(xl6TextEquals(name,"remove")){second=&integer;two="count";optional=1;}
            }
        }else if(xl6TextEquals(name,"contains") && kind==XL6_SEM_CONTAINER_DICT){
            first=&string;one="key";
        }else if(xl6TextEquals(name,"push") || xl6TextEquals(name,"append") || xl6TextEquals(name,"removeValue") ||
                 xl6TextEquals(name,"add") || xl6TextEquals(name,"contains") || xl6TextEquals(name,"indexOf")){
            first=item;one="value";
        }else if(xl6TextEquals(name,"reserve") || xl6TextEquals(name,"resize") || xl6TextEquals(name,"trimTo")){
            first=&integer;one="count";
        }else if(xl6TextEquals(name,"isDisjoint")){
            first=concrete;one="other";
        }
        /* Only the function type clone escapes this stack. The signature
         * formatter borrows static names and tests default presence by arity. */
        XL6_AstNode* a[]={(XL6_AstNode*)first};
        XL6_AstNode* b[]={(XL6_AstNode*)second,NULL};
        XL6_AstNode left={.kind=XL6_AST_PARAM,.text=one,.children=a,.childCount=1,.childCapacity=1};
        XL6_AstNode right={.kind=XL6_AST_PARAM,.text=two,.children=b,.childCount=1+optional,.childCapacity=2};
        XL6_AstNode* children[]={&left,&right};
        XL6_AstNode params={.kind=XL6_AST_LIST,.children=children,.childCount=second ? 2 : first ? 1 : 0,.childCapacity=2};
        XL6_AstNode* parts[]={NULL,&params};
        XL6_AstNode decl={.kind=XL6_AST_FUNC,.children=parts,.childCount=2,.childCapacity=2};
        const char* resultName=xlsSemContainerResultName(ctx,concrete,name);
        XL6_AstNode result={.kind=XL6_AST_TYPE,.text=(char*)resultName};
        XL6_AstNode* value=&result;
        XL6_AstNode returns={.kind=XL6_AST_RETURN_TYPES,.children=&value,.childCount=1,.childCapacity=1};
        xlsSemBuiltinMethod(ctx,signature,name,&params,&returns,&decl,query);
    }
}
