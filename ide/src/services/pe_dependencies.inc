/* Inspect the file without loading it. Only the deployed Win64 target is
 * accepted. Resolve RVAs against on-disk section ranges, not virtual sizes. */
typedef struct delivery_image {
    const unsigned char* bytes;
    size_t length;
    const IMAGE_SECTION_HEADER* sections;
    WORD count;
} delivery_image;
static const void* imageSpan(const delivery_image* i,DWORD rva,size_t n)
{
    for(WORD k=0;k<i->count;++k) {
        const IMAGE_SECTION_HEADER* s=&i->sections[k];
        if(rva<s->VirtualAddress) continue;
        size_t offset=(size_t)rva-s->VirtualAddress;
        if(offset>s->SizeOfRawData || n>s->SizeOfRawData-offset) continue;
        size_t pos=(size_t)s->PointerToRawData+offset;
        if(pos<=i->length && n<=i->length-pos) return i->bytes+pos;
    }
    return NULL;
}
static int deliveryLeaf(const char* name)
{
    return name && *name && name[0]!='.' && strlen(name)<248 && !strpbrk(name,"\\/<>:\"|?*") &&
           xidePathHasExtension(name,".dll");
}
typedef int (*delivery_visit)(void*,const char*,const char*);
static int imageImports(delivery_image* i,const char* path,delivery_visit visit,void* context)
{
    if(i->length<sizeof(IMAGE_DOS_HEADER)) return 0;
    const IMAGE_DOS_HEADER* dos=(const IMAGE_DOS_HEADER*)i->bytes;
    if(dos->e_magic!=IMAGE_DOS_SIGNATURE || dos->e_lfanew<0 ||
       (size_t)dos->e_lfanew>i->length || i->length-dos->e_lfanew<sizeof(IMAGE_NT_HEADERS64))return 0;
    const IMAGE_NT_HEADERS64* nt=(const IMAGE_NT_HEADERS64*)(i->bytes+dos->e_lfanew);
    if(nt->Signature!=IMAGE_NT_SIGNATURE || nt->FileHeader.Machine!=IMAGE_FILE_MACHINE_AMD64 ||
       nt->OptionalHeader.Magic!=IMAGE_NT_OPTIONAL_HDR64_MAGIC ||
       nt->FileHeader.SizeOfOptionalHeader<sizeof(IMAGE_OPTIONAL_HEADER64))return 0;
    size_t base=(size_t)dos->e_lfanew+offsetof(IMAGE_NT_HEADERS64,OptionalHeader)+nt->FileHeader.SizeOfOptionalHeader;
    i->count=nt->FileHeader.NumberOfSections;
    if(base>i->length || i->count>(i->length-base)/sizeof(IMAGE_SECTION_HEADER)) return 0;
    i->sections=(const IMAGE_SECTION_HEADER*)(i->bytes+base);
    if(nt->OptionalHeader.NumberOfRvaAndSizes<=IMAGE_DIRECTORY_ENTRY_IMPORT) return 1;
    DWORD rva=nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress;
    if(!rva) return 1;
    for(int j=0;j<4096;++j) {
        const IMAGE_IMPORT_DESCRIPTOR* dep=imageSpan(i,rva,sizeof(*dep));
        if(!dep || rva>UINT32_MAX-sizeof(*dep))return 0;
        if(!dep->Name)return 1;
        char name[256]; size_t n=0;
        for(;n<sizeof(name);++n) {
            const char* c=dep->Name<=UINT32_MAX-n ? imageSpan(i,dep->Name+(DWORD)n,1):NULL;
            if(!c)return 0;
            if(!(name[n]=*c))break;
        }
        if(n==sizeof(name) || !deliveryLeaf(name) || !visit(context,path,name))return 0;
        rva+=(DWORD)sizeof(*dep);
    }
    return 0;
}
static int walkImage(const char* path,delivery_visit visit,void* context)
{
    wchar_t* wide=xidePathNativeWide(path);
    HANDLE file=wide ? CreateFileW(wide,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,0,NULL) : INVALID_HANDLE_VALUE;
    free(wide);
    if(file==INVALID_HANDLE_VALUE)return 0;
    LARGE_INTEGER size;
    HANDLE mapping=GetFileSizeEx(file,&size) && size.QuadPart>0 ?
        CreateFileMappingW(file,NULL,PAGE_READONLY,0,0,NULL):NULL;
    delivery_image i={0};
    if(mapping) i.bytes=MapViewOfFile(mapping,FILE_MAP_READ,0,0,0);
    int okay=0;
    if(i.bytes) {
        i.length=(size_t)size.QuadPart;
        okay=imageImports(&i,path,visit,context);
        UnmapViewOfFile(i.bytes);
    }
    if(mapping) CloseHandle(mapping);
    CloseHandle(file);
    return okay;
}
