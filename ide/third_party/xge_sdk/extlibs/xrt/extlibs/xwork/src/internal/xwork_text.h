#ifndef XWORK_TEXT_INC_H
#define XWORK_TEXT_INC_H
#include "xwork_internal.h"
#include "../../../xcp936/xcp936.h"

/* Shared by file pages, process previews and grep. Never transcode the
 * retained file. Cursors and scan budgets always refer to source bytes. */
typedef struct {
    xencoding Unicode;
    unsigned Page;
    size_t Bom;
    const char *Name;
    const char *Source;
} xwork_text_codec;

static inline bool xwork__codec_name(const char *Name, xwork_text_codec *C)
{
    static const struct { const char *Name; xencoding Unicode; } Known[] = {
        {"utf-8",XENCODING_UTF8}, {"utf-16le",XENCODING_UTF16_LE},
        {"utf-16be",XENCODING_UTF16_BE}, {"utf-32le",XENCODING_UTF32_LE},
        {"utf-32be",XENCODING_UTF32_BE}
    };
    memset(C,0,sizeof(*C));
    if (!Name || !strcmp(Name,"auto")) return true;
    for (size_t i=0;i<sizeof(Known)/sizeof(*Known);i++)
        if (!strcmp(Name,Known[i].Name)) {
            C->Name=Known[i].Name;
            C->Unicode=Known[i].Unicode;
            return true;
        }
    if (!strcmp(Name,"gbk") || !strcmp(Name,"cp936")) {
        C->Page=936; C->Name="gbk"; return true;
    }
#ifdef _WIN32
    if (!strcmp(Name,"oem")) { C->Page=GetOEMCP(); C->Name="oem"; }
    else if (!strcmp(Name,"ansi")) { C->Page=GetACP(); C->Name="ansi"; }
    else return false;
    if (C->Page==CP_UTF8) return xwork__codec_name("utf-8",C);
    return IsValidCodePage(C->Page)!=0;
#else
    return false;
#endif
}

static inline size_t xwork__utf8_prefix(const unsigned char *P,size_t N)
{
    if (!N) return 0;
    size_t I=N-1;
    while (I && N-I<4 && (P[I]&0xc0)==0x80) I--;
    unsigned char B=P[I];
    if ((B>=0xc2 && B<=0xdf && N-I<2) || (B>=0xe0 && B<=0xef && N-I<3) ||
        (B>=0xf0 && B<=0xf4 && N-I<4)) return I;
    return N;
}

static inline bool xwork__codec_probe(xwork_text_codec *C,const char *Name,const unsigned char *P,
                                size_t N,bool More,bool Process)
{
    if (!xwork__codec_name(Name,C)) return false;
    xencodingguess G=xrtEncodingGuess((xbytesview){P,N});
    if (C->Name) {
        if (G.BomSize && C->Unicode!=G.Encoding) return false;
        C->Source="explicit";
        C->Bom=G.BomSize;
        return true;
    }
    if (G.BomSize || (G.Confidence>=70 && G.Encoding!=XENCODING_UTF8)) {
        const char *Wide=G.Encoding==XENCODING_UTF16_LE?"utf-16le":
                         G.Encoding==XENCODING_UTF16_BE?"utf-16be":
                         G.Encoding==XENCODING_UTF32_LE?"utf-32le":
                         G.Encoding==XENCODING_UTF32_BE?"utf-32be":"utf-8";
        xwork__codec_name(Wide,C);
        C->Source=G.BomSize?"BOM":"inferred";
        C->Bom=G.BomSize;
        return true;
    }
    if (G.Encoding==XENCODING_UTF8 || !N ||
        (More && xrtUtf8Valid(xrtStrViewN((const char*)P,xwork__utf8_prefix(P,N)),NULL)))
        return xwork__codec_name("utf-8",C);
    for (size_t i=0;i<N;i++)
        if (P[i]<32 && P[i]!='\r' && P[i]!='\n' && P[i]!='\t' &&
            P[i]!='\f' && !(Process && P[i]==27))
            return xwork__codec_name("utf-8",C);
    /* Prefer the producer's system code page. GBK is also available on
     * platforms without native code pages. No best-fit substitutions. */
    const char *Candidates[]={
#ifdef _WIN32
        Process?"oem":"ansi",Process?"ansi":"oem",
#endif
        "gbk"
    };
    for (size_t i=0;i<sizeof(Candidates)/sizeof(*Candidates);i++) {
        if (!xwork__codec_name(Candidates[i],C) || !C->Page) continue;
        if (C->Page==936) {
            size_t j=0;
            while (j<N) {
                uint32_t ch;
                size_t used=xcp936Decode(P+j,N-j,&ch);
                if (!used) break;
                j+=used;
            }
            if (j!=N && !(More && j+1==N && P[j]>=0x81 && P[j]<=0xfe)) continue;
        }
#ifdef _WIN32
        else if (MultiByteToWideChar(C->Page,MB_ERR_INVALID_CHARS,(const char*)P,(int)N,NULL,0)<=0 &&
                 !(More && N>1 && IsDBCSLeadByteEx(C->Page,P[N-1]) &&
                   MultiByteToWideChar(C->Page,MB_ERR_INVALID_CHARS,(const char*)P,(int)N-1,NULL,0)>0))
            continue;
#endif
        C->Source="fallback";
        return true;
    }
    return xwork__codec_name("utf-8",C);
}

static inline uint16 xwork__text_unit(const unsigned char *P,bool BE)
{
    return (uint16)(BE ? (P[0]<<8)|P[1] : (P[1]<<8)|P[0]);
}

/* Return consumed bytes, zero on malformed or incomplete input. */
static inline size_t xwork__text_scalar(const xwork_text_codec *C,const unsigned char *P,size_t N,
                                  uint32 *Scalar)
{
    if (!N) return 0;
    size_t Used=0;
    if (C->Unicode==XENCODING_UTF8)
        return xrtUtf8Decode(xrtStrViewN((const char*)P,N),Scalar,&Used)==XUTF_OK?Used:0;
    uint16 Units[2];
    if (C->Page==936) {
        uint32_t ch;
        size_t n=xcp936Decode(P,N,&ch);
        if (n) *Scalar=ch;
        return n;
    }
    if (C->Page) {
#ifdef _WIN32
        size_t Bytes;
        if (P[0]<128) { *Scalar=P[0];return 1; }
        Bytes=IsDBCSLeadByteEx(C->Page,P[0])?2:1;
        if (Bytes>N || MultiByteToWideChar(C->Page,MB_ERR_INVALID_CHARS,(const char*)P,
                                           (int)Bytes,(wchar_t*)Units,2)!=1) return 0;
        *Scalar=Units[0];
        return Bytes;
#else
        return 0;
#endif
    }
    if (N<2) return 0;
    bool BE=C->Unicode==XENCODING_UTF16_BE || C->Unicode==XENCODING_UTF32_BE;
    Units[0]=xwork__text_unit(P,BE);
    if (N>=4) Units[1]=xwork__text_unit(P+2,BE);
    if (C->Unicode==XENCODING_UTF32_LE || C->Unicode==XENCODING_UTF32_BE) {
        if (N<4) return 0;
        *Scalar=((uint32)Units[BE?0:1]<<16)|Units[BE?1:0];
        return *Scalar<=0x10ffff && (*Scalar<0xd800 || *Scalar>0xdfff)?4:0;
    }
    return xrtUtf16Decode((xutf16view){Units,N>=4?2u:1u},Scalar,&Used)==XUTF_OK?Used*2:0;
}

typedef struct {
    xwork_text_codec Codec;
    xwork_runtime *Runtime;
    xwork_codec_cache_entry Key;
    bool Ascii, Process;
    xfile File;
    uint64_t Size,Position;
    size_t At,Count;
    unsigned char Data[12288];
} xwork_text_reader;

/* Keep only successful decisions, never document bytes or guessed write
 * permissions. Content sample guards same-size rewrites within one clock tick. */
static inline bool xwork__codec_cache(xwork_text_reader *R,bool Save)
{
    xwork_runtime *Runtime=R->Runtime;
    xwork_codec_cache_entry *K=&R->Key;
    if (!Runtime || !K->Identity) return false;
    size_t Slot=(K->Identity ^ K->Sample)%32u;
    xrtMutexLock(Runtime->pLock);
    xwork_codec_cache_entry *E=&Runtime->Codecs[Slot];
    bool Same=E->Name && E->Identity==K->Identity && E->Device==K->Device &&
        E->Size==K->Size && E->Modified==K->Modified && E->Changed==K->Changed &&
        E->Sample==K->Sample && E->Process==K->Process;
    if (Save) {
        if (!R->Ascii && (!Same || strcmp(E->Source,"explicit") ||
                          (R->Codec.Source && !strcmp(R->Codec.Source,"explicit")))) {
            *E=*K;
            E->Name=R->Codec.Name;
            E->Source=R->Codec.Source?R->Codec.Source:"validated sample";
        }
    } else if (Same) {
        xwork__codec_name(E->Name,&R->Codec);
        R->Codec.Source=E->Source;
    }
    xrtMutexUnlock(Runtime->pLock);
    return Same;
}

/* An ASCII header cannot choose a code page for the rest of the file.
 * Re-probe on the first block with actual evidence before emitting it. */
static inline bool xwork__ascii_only(const unsigned char *P,size_t N)
{
    for (size_t i=0;i<N;i++) if (!P[i] || P[i]>=128) return false;
    return true;
}

static inline bool xwork__reader_codec(xwork_text_reader *R,xwork_agent *Agent,const char *Name,bool Process)
{
    xfileinfo Info;
    R->Process=Process;
    bool Auto=!Name || !strcmp(Name,"auto");
    if (Agent && xrtFileStat(R->File,&Info) && Info.Size==R->Size && Info.Identity) {
        uint64_t Hash=2166136261u;
        for (size_t i=0;i<R->Count;i++) Hash=(Hash^R->Data[i])*16777619u;
        R->Runtime=Agent->pRuntime;
        R->Key=(xwork_codec_cache_entry){Info.Device,Info.Identity,Info.Size,Hash,
            Info.Modified,Info.Changed,NULL,NULL,Process};
        if (Auto && xwork__codec_cache(R,false)) {
            xencoding Bom=xrtEncodingBom((xbytesview){R->Data,R->Count},&R->Codec.Bom);
            return !R->Codec.Bom || R->Codec.Unicode==Bom;
        }
    }
    R->Ascii=Auto && xwork__ascii_only(R->Data,R->Count);
    return xwork__codec_probe(&R->Codec,Name,R->Data,R->Count,R->Count<R->Size,Process);
}

/* For ambiguous short CJK samples report a candidate, never silently
 * authorize this interpretation for a write. */
static inline bool xwork__wide_candidate(xwork_buf *B,const unsigned char *P,size_t N)
{
    if (N<6 || (N&1)) return true;
    if (N>48) N=48;
    for (unsigned be=0;be<2;be++) {
        char Sample[96];
        size_t Len=0, Han=0;
        for (size_t i=0;i<N;i+=2) {
            uint32 c=xwork__text_unit(P+i,be!=0);
            if (c>=0x4e00 && c<=0x9fff) Han++;
            else if (c<32 || c>126) break;
            Len+=xrtUtf8Encode(c,Sample+Len);
            if (i+2==N && Han>=3 && Han*8>=N*3 &&
                !xwork__buf_appendf(B,"ambiguous text: verify encoding=utf-16%s candidate: %.*s\n",
                                    be?"be":"le",(int)Len,Sample)) return false;
        }
    }
    return true;
}

static inline bool xwork__text_fill(xwork_text_reader *R)
{
    uint64_t Remaining=R->Size-R->Position;
    if (R->Count-R->At>=8 || R->Count-R->At==Remaining) return true;
    size_t Want=Remaining>sizeof(R->Data)?sizeof(R->Data):(size_t)Remaining;
    R->At=0;
    if (!xrtReadAtFull(R->File,R->Position,R->Data,Want,&R->Count) || R->Count!=Want) return false;
    if (R->Ascii && !xwork__ascii_only(R->Data,Want)) {
        R->Ascii=false;
        /* A late block cannot introduce a BOM or switch to wide code units. */
        xwork_text_codec C;
        if (xwork__codec_probe(&C,NULL,R->Data,Want,Remaining>Want,R->Process) && C.Page)
            R->Codec=C;
    }
    return true;
}

static inline void xwork__text_seek(xwork_text_reader *R,uint64_t Offset)
{
    R->At=R->Count=0;
    R->Position=Offset;
}

/* Read a scalar with universal newlines. The caller may roll back by
 * retaining Position before a scalar that does not fit the preview. */
static inline int xwork__text_next(xwork_text_reader *R,uint32 *Scalar)
{
    if (R->Position==R->Size) return 0;
    if (!xwork__text_fill(R)) return -1;
    const unsigned char *P=R->Data+R->At;
    size_t Left=R->Count-R->At;
    size_t N=xwork__text_scalar(&R->Codec,P,Left,Scalar);
    if (!N) return -2;
    if (!*Scalar) return -3;
    if (*Scalar=='\r') {
        uint32 Next;
        size_t Extra=xwork__text_scalar(&R->Codec,P+N,Left-N,&Next);
        if (Extra && Next=='\n') N+=Extra;
        *Scalar='\n';
    }
    R->At+=N;
    R->Position+=N;
    return 1;
}
#endif
