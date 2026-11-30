#ifndef XL6_FOREIGN_OWNED_OUTPUT_DECL_H
#define XL6_FOREIGN_OWNED_OUTPUT_DECL_H
static inline int xl6ForeignOwnedOutputRead(const XL6_AstNode* attr,XL6_ForeignOwnedOutputContract* output)
{
    XL6_ForeignOwnedOutputContract row={0};int32 data,size;char pointer[32],count[24],allocator[16];
    if(!attr || !attr->text || (strcmp(attr->text,"c_output_bytes") && strcmp(attr->text,"c_output_text")) ||
       (attr->childCount!=6 && attr->childCount!=7) ||
       !xl6ForeignDecimalInt(attr->children[0],&data) || data<0 || data>=64 ||
       !xl6ForeignDecimalInt(attr->children[1],&size) || size<=data || size>=64 ||
       !xl6ForeignQuotedText(attr->children[2],pointer,sizeof(pointer)) ||
       !xl6ForeignQuotedText(attr->children[3],count,sizeof(count)) ||
       !xl6ForeignQuotedText(attr->children[4],allocator,sizeof(allocator)) || strcmp(allocator,"xrt") ||
       !xl6ForeignDecimalInt(attr->children[5],&row.successCode))return 0;
    row.pointerAbi=!strcmp(pointer,"void*") ? XL6_FOREIGN_OWNED_OUTPUT_VOID:
        !strcmp(pointer,"char*") ? XL6_FOREIGN_OWNED_OUTPUT_CHAR:
        !strcmp(pointer,"unsigned char*") ? XL6_FOREIGN_OWNED_OUTPUT_UCHAR:0;
    row.sizeAbi=!strcmp(count,"size_t") ? XL6_FOREIGN_OWNED_OUTPUT_SIZE:
        !strcmp(count,"uint64_t") ? XL6_FOREIGN_OWNED_OUTPUT_U64:
        !strcmp(count,"int") ? XL6_FOREIGN_OWNED_OUTPUT_INT:0;
    row.kind=!strcmp(attr->text,"c_output_text") ? XL6_FOREIGN_OWNED_OUTPUT_TEXT:XL6_FOREIGN_OWNED_OUTPUT_BYTES;
    if(!row.pointerAbi || !row.sizeAbi || (row.kind==XL6_FOREIGN_OWNED_OUTPUT_TEXT && row.pointerAbi!=XL6_FOREIGN_OWNED_OUTPUT_CHAR))return 0;
    if(attr->childCount==7){
        const XL6_AstNode* extra=attr->children[6];
        int32 scalar;
        if(row.kind==XL6_FOREIGN_OWNED_OUTPUT_TEXT && extra && extra->kind==XL6_AST_NAME &&
            extra->text && !strcmp(extra->text,"utf8"))row.trustedUtf8=1;
        else {
            if(!xl6ForeignDecimalInt(extra,&scalar) || scalar<=size || scalar>=64)return 0;
            row.scalarIndexPlusOne=(uint8)(scalar+1);
        }
    }
    row.dataIndex=(uint32)data;row.sizeIndex=(uint32)size;if(output)*output=row;return 1;
}
#endif
