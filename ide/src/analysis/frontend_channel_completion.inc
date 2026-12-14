#include "analysis/frontend_channel_async.inc"

/* The ABI lists are also the semantic checker's source of channel names.
 * Project only calls, never the removed Into variants or a write target. */
static void xlsSemChannelMembers(XL6_SemContext* ctx,const XL6_AstNode* concrete,
    XL6_AstNode* query,xls_signature_scope* signature)
{
    static const char* const methods[]={
#define XL6_CHANNEL_SEND_OP(Id,Name,Mode,Timed,Cancelled,Label) Name,
#include "src/abi/xl6_channel_send_ops.inc"
#undef XL6_CHANNEL_SEND_OP
#define XL6_CHANNEL_RECEIVE_OP(Id,Name,Mode,Timed,Cancelled) Name,
#include "src/abi/xl6_channel_receive_ops.inc"
#undef XL6_CHANNEL_RECEIVE_OP
        "close","count","isClosed"
    };
    XL6_CompletionQuery* q=ctx->completionQuery;
    const XL6_AstNode* types=xl6SemTypeNodeGenericArgs(concrete);
    if(!types || types->childCount!=1){q->error="missing channel element type";return;}
    xlsSemChannelAsyncMembers(ctx,types,query,signature);
    if(q->error || (signature && signature->targetName &&
       xl6StdlibImplicitMethodInternalName("channel",signature->targetName)))return;
    if(!xlsSemPositionalSignature(ctx,signature))return;
    XL6_AstNode timeout={.kind=XL6_AST_TYPE,.text="int"},deadline={.kind=XL6_AST_TYPE,.text="uint64"};
    XL6_AstNode token={.kind=XL6_AST_TYPE,.text="CancellationToken"};
    XL6_AstNode* received=NULL;
    for(size_t i=0;i<sizeof(methods)/sizeof(*methods) && !q->error;++i){
        const char* name=methods[i];
        if(signature && !xl6TextEquals(signature->targetName,name))continue;
        int send=xl6SemChannelSendMode(name),receive=xl6SemChannelReceiveMode(name);
        int mode=send>=0 ? send : receive;
        xls_intrinsic_arg args[3];
        size_t count=0;
        if(send>=0)args[count++]=(xls_intrinsic_arg){"value",types->children[0]};
        if(mode==2)args[count++]=(xls_intrinsic_arg){"timeoutMs",&timeout};
        if(mode==3)args[count++]=(xls_intrinsic_arg){"deadlineMs",&deadline};
        if(xl6SemChannelSendCancelled(name) || xl6SemChannelReceiveCancelled(name))
            args[count++]=(xls_intrinsic_arg){"token",&token};
        if(receive>=0){
            if(!received){
                /* All receive modes use the same status and nullable payload.
                 * Ask the front end once, without changing the cursor AST. */
                XL6_AstNode member=*query;
                member.text=(char*)name;
                XL6_AstNode* callee=&member;
                XL6_AstNode call={.kind=XL6_AST_CALL,.children=&callee,.childCount=1,.childCapacity=1};
                received=xl6SemCloneChannelReceiveReturns(ctx,&call);
                if(!received){q->error="cannot resolve channel receive result";break;}
            }
            xlsSemDirectMethod(ctx,signature,query,name,args,count,received);
        }else{
            const char* result=xlsSemChannelResultName(name);
            if(!result && !xl6TextEquals(name,"close")){q->error="unknown channel result";break;}
            XL6_AstNode type={.kind=XL6_AST_TYPE,.text=(char*)result};
            XL6_AstNode* value=&type;
            XL6_AstNode returns={.kind=XL6_AST_RETURN_TYPES,.children=&value,.childCount=1,.childCapacity=1};
            xlsSemDirectMethod(ctx,signature,query,name,args,count,result ? &returns : NULL);
        }
    }
    xl6AstFree(received);
}
