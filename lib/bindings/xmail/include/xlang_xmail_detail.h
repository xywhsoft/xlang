/* internal: extlibs/xmail/src/internal/xrt_mail.h */
/* ========================================================================== */

#if defined(XMAIL_FEATURE_MAIL_CORE) || \
	defined(XMAIL_FEATURE_MAIL_CHARSET) || \
	defined(XMAIL_FEATURE_MAIL_CODEC) || \
	defined(XMAIL_FEATURE_MAIL_HEADER) || \
	defined(XMAIL_FEATURE_MAIL_WORD) || \
	defined(XMAIL_FEATURE_MAIL_ADDRESS) || \
	defined(XMAIL_FEATURE_MAIL_DATE) || \
	defined(XMAIL_FEATURE_MAIL_ID) || \
	defined(XMAIL_FEATURE_MAIL_PARAM) || \
	defined(XMAIL_FEATURE_MAIL_MULTIPART) || \
	defined(XMAIL_FEATURE_MAIL_WIRE) || \
	defined(XMAIL_FEATURE_MAIL_MESSAGE) || \
	defined(XMAIL_FEATURE_MAIL_TREE) || \
	defined(XMAIL_FEATURE_MAIL_BUILD) || \
	defined(XMAIL_FEATURE_MAIL_COMPOSE) || \
	defined(XMAIL_FEATURE_MAIL_NET) || \
	defined(XMAIL_FEATURE_MAIL_NET_TLS) || \
	defined(XMAIL_FEATURE_MAIL_NET_DEFLATE)
#ifndef XRT_INTERNAL_MAIL_H
#define XRT_INTERNAL_MAIL_H


#if defined(XMAIL_FEATURE_MAIL_CODEC)
#endif

#if defined(XMAIL_FEATURE_MAIL_CHARSET)
#endif

#if defined(XMAIL_FEATURE_MAIL_HEADER)
#endif

#if defined(XMAIL_FEATURE_MAIL_WORD)
#endif

#if defined(XMAIL_FEATURE_MAIL_ADDRESS)
#endif

#if defined(XMAIL_FEATURE_MAIL_DATE)
#endif

#if defined(XMAIL_FEATURE_MAIL_ID)
#endif

#if defined(XMAIL_FEATURE_MAIL_PARAM)
#endif

#if defined(XMAIL_FEATURE_MAIL_MULTIPART)
#endif

#if defined(XMAIL_FEATURE_MAIL_MESSAGE)
#endif

#if defined(XMAIL_FEATURE_MAIL_TREE)
#endif

#if defined(XMAIL_FEATURE_MAIL_BUILD)
#endif

#if defined(XMAIL_FEATURE_MAIL_COMPOSE)
#endif

#if defined(XMAIL_FEATURE_MAIL_WIRE)
#endif

#if defined(XMAIL_FEATURE_MAIL_NET)
#endif

#include <string.h>



#if defined(XMAIL_FEATURE_MAIL_CORE)

/* 邮件扩展只通过 XRT 的公开错误入口发布错误。 */
#define __xrtMailSetInvalidArgument() \
	xrtSetErrorInfo(XERR_ARGUMENT, "xrt.mail", 0, "invalid argument")
#define __xrtMailSetRange() \
	xrtSetErrorInfo(XERR_RANGE, "xrt.mail", 0, "value out of range")
#define __xrtMailSetSizeOverflow() \
	xrtSetErrorInfo(XERR_RANGE, "xrt.mail", 0, "size overflow")



#if defined(XMAIL_FEATURE_MAIL_CHARSET)

/* 无错误副作用地查询和转换内置邮件字符集。 */
bool __xrtMailCharsetSupported(xstrview Charset);

bool __xrtMailCharsetToUtf8(
	xstrview Charset,
	xbytesview Source,
	char* sOutput,
	size_t iCapacity,
	size_t* pOutputSize
);

#endif



/* 检查字符串视图的指针和长度组合。 */
static inline bool __xrtMailViewValid(xstrview Text)
{
	return xrtMemRangeValid(Text.Data, Text.Size);
}



/* 从明确地址与长度创建借用字符串视图。 */
static inline xstrview __xrtMailView(const char* sText, size_t iSize)
{
	xstrview Text;

	Text.Data = sText;
	Text.Size = iSize;
	return Text;
}



/* 从有效视图中创建子视图，并避免对空指针执行零偏移运算。 */
static inline xstrview __xrtMailSlice(
	xstrview Text,
	size_t iStart,
	size_t iSize
)
{
	return __xrtMailView(
		Text.Data != NULL ? Text.Data + iStart : NULL,
		iSize
	);
}



/* 返回邮件编码统一使用的大写十六进制字符。 */
static inline char __xrtMailHex(unsigned char iValue)
{
	static const char sDigits[] = "0123456789ABCDEF";

	return sDigits[iValue & 0x0Fu];
}



/* 把一个十六进制字符转换为数值。 */
static inline int __xrtMailHexValue(unsigned char iByte)
{
	if ( (iByte >= (unsigned char)'0') && (iByte <= (unsigned char)'9') ) {
		return (int)(iByte - (unsigned char)'0');
	}
	if ( (iByte >= (unsigned char)'A') && (iByte <= (unsigned char)'F') ) {
		return (int)(iByte - (unsigned char)'A') + 10;
	}
	if ( (iByte >= (unsigned char)'a') && (iByte <= (unsigned char)'f') ) {
		return (int)(iByte - (unsigned char)'a') + 10;
	}
	return -1;
}



/* 把 ASCII 字节转换为小写，非 ASCII 字节保持不变。 */
static inline unsigned char __xrtMailAsciiLower(unsigned char iByte)
{
	if ( (iByte >= (unsigned char)'A') && (iByte <= (unsigned char)'Z') ) {
		return (unsigned char)(iByte + ((unsigned char)'a' - (unsigned char)'A'));
	}
	return iByte;
}



/* 判断两个显式长度文本是否按 ASCII 大小写不敏感规则相等。 */
static inline bool __xrtMailAsciiEqualI(xstrview Left, xstrview Right)
{
	if ( Left.Size != Right.Size ) {
		return false;
	}
	for ( size_t i = 0; i < Left.Size; i++ ) {
		if ( __xrtMailAsciiLower((unsigned char)Left.Data[i]) !=
			 __xrtMailAsciiLower((unsigned char)Right.Data[i]) ) {
			return false;
		}
	}
	return true;
}



/* 判断字节是否属于 RFC 5322 atext。 */
static inline bool __xrtMailAtext(unsigned char iByte)
{
	return ((iByte >= (unsigned char)'A') && (iByte <= (unsigned char)'Z')) ||
		((iByte >= (unsigned char)'a') && (iByte <= (unsigned char)'z')) ||
		((iByte >= (unsigned char)'0') && (iByte <= (unsigned char)'9')) ||
		(iByte == (unsigned char)'!') || (iByte == (unsigned char)'#') ||
		(iByte == (unsigned char)'$') || (iByte == (unsigned char)'%') ||
		(iByte == (unsigned char)'&') || (iByte == (unsigned char)'\'') ||
		(iByte == (unsigned char)'*') || (iByte == (unsigned char)'+') ||
		(iByte == (unsigned char)'-') || (iByte == (unsigned char)'/') ||
		(iByte == (unsigned char)'=') || (iByte == (unsigned char)'?') ||
		(iByte == (unsigned char)'^') || (iByte == (unsigned char)'_') ||
		(iByte == (unsigned char)'`') || (iByte == (unsigned char)'{') ||
		(iByte == (unsigned char)'|') || (iByte == (unsigned char)'}') ||
		(iByte == (unsigned char)'~');
}



/* 执行带溢出检查的 size_t 加法。 */
static inline bool __xrtMailSizeAdd(
	size_t iLeft,
	size_t iRight,
	size_t* pResult
)
{
	if ( iRight > (SIZE_MAX - iLeft) ) {
		__xrtMailSetSizeOverflow();
		return false;
	}
	*pResult = iLeft + iRight;
	return true;
}



/* 把 uint64 写成不带末尾零字节的十进制文本。 */
size_t __xrtMailUint64Write(char* sOutput, uint64 iValue);



/* 设置带稳定邮件错误代码的协议错误。 */
static inline void __xrtMailError(
	xerrkind Kind,
	xmailerror Code,
	cstr sMessage
)
{
	xrtSetErrorInfo(Kind, "xrt.mail", (int32)Code, sMessage);
}

#endif

#endif
#endif


/* ========================================================================== */
/* internal: extlibs/xmail/src/internal/xrt_mail_net.h */
/* ========================================================================== */

#if defined(XMAIL_FEATURE_MAIL_NET) || \
	defined(XMAIL_FEATURE_MAIL_NET_TLS) || \
	defined(XMAIL_FEATURE_MAIL_NET_DEFLATE)
#ifndef XRT_INTERNAL_MAIL_NET_H
#define XRT_INTERNAL_MAIL_NET_H


#if defined(XMAIL_FEATURE_MAIL_NET_DEFLATE)
#endif



#if defined(XMAIL_FEATURE_MAIL_NET)

#if defined(XMAIL_FEATURE_MAIL_NET_DEFLATE) && \
	(!defined(XRT_FEATURE_DEFLATE) || !defined(XRT_FEATURE_INFLATE))
	#error "XMAIL_FEATURE_MAIL_NET_DEFLATE requires Deflate and Inflate"
#endif

/* 同步协议客户端共享的传输对象，不向公共 API 隐藏 XRT 网络对象。 */
typedef struct __xmailtransport {
	xnetstream* Tcp;
	#if defined(XMAIL_FEATURE_MAIL_NET_TLS)
		xtlsstream* Tls;
	#endif
	bytes Pending;
	size_t PendingSize;
	size_t PendingCapacity;
	size_t PendingConsumed;
	size_t LineLimit;
	size_t ReadChunk;
	size_t WriteChunk;
	xmailsecurity Security;
	#if defined(XMAIL_FEATURE_MAIL_NET_DEFLATE)
		xdeflate* Deflater;
		xinflate* Inflater;
		bytes DeflatePrefix;
		size_t DeflatePrefixSize;
		size_t DeflatePrefixConsumed;
		xnetbytes* DeflateInput;
		size_t DeflateInputConsumed;
	#endif
} __xmailtransport;



/* 协议客户端共享的动态文本只负责所有权，不解释任何协议字段。 */
typedef struct __xmailtext {
	char* Data;
	size_t Size;
	size_t Capacity;
} __xmailtext;



bool __xrtMailTextSet(__xmailtext* pText, xstrview Value);



void __xrtMailTextDestroy(__xmailtext* pText);



bool __xrtMailTransportOpen(
	__xmailtransport* pTransport,
	const xmailnetconfig* pConfig,
	double iDeadline,
	xcancel* pCancel
);



bool __xrtMailTransportSend(
	__xmailtransport* pTransport,
	const void* pData,
	size_t iSize,
	double iDeadline,
	xcancel* pCancel
);



bool __xrtMailTransportWrite(
	__xmailtransport* pTransport,
	const void* pData,
	size_t iSize,
	bool bFlush,
	double iDeadline,
	xcancel* pCancel
);



xnetbytes* __xrtMailTransportRawRecv(
	__xmailtransport* pTransport,
	double iDeadline,
	xcancel* pCancel
);



bool __xrtMailTransportRawSend(
	__xmailtransport* pTransport,
	const void* pData,
	size_t iSize,
	double iDeadline,
	xcancel* pCancel
);



bool __xrtMailTransportReserve(
	__xmailtransport* pTransport,
	size_t iAppend
);



void __xrtMailTransportConsume(__xmailtransport* pTransport);



bool __xrtMailTransportLine(
	__xmailtransport* pTransport,
	xstrview* pLine,
	double iDeadline,
	xcancel* pCancel
);



bool __xrtMailTransportRead(
	__xmailtransport* pTransport,
	void* pBuffer,
	size_t iCapacity,
	size_t* pRead,
	double iDeadline,
	xcancel* pCancel
);



bool __xrtMailTransportClose(
	__xmailtransport* pTransport,
	double iDeadline
);



bool __xrtMailTransportAbort(__xmailtransport* pTransport);



/* 不可恢复的协议故障中止连接，同时保留原始诊断。 */
void __xrtMailTransportAbortPreserveError(__xmailtransport* pTransport);



void __xrtMailTransportDestroy(__xmailtransport* pTransport);



#if defined(XMAIL_FEATURE_MAIL_NET_DEFLATE)
bool __xrtMailTransportDeflateStart(
	__xmailtransport* pTransport,
	const xdeflateconfig* pDeflate,
	const xinflateconfig* pInflate
);



bool __xrtMailTransportDeflateSend(
	__xmailtransport* pTransport,
	const void* pData,
	size_t iSize,
	bool bFlush,
	double iDeadline,
	xcancel* pCancel
);



bool __xrtMailTransportDeflateFill(
	__xmailtransport* pTransport,
	double iDeadline,
	xcancel* pCancel
);



bool __xrtMailTransportDeflated(const __xmailtransport* pTransport);



void __xrtMailTransportDeflateDestroy(__xmailtransport* pTransport);
#endif



#if defined(XMAIL_FEATURE_MAIL_NET_TLS)
bool __xrtMailTransportTlsOpen(
	__xmailtransport* pTransport,
	const xmailnetconfig* pConfig,
	double iDeadline,
	xcancel* pCancel
);



bool __xrtMailTransportStartTls(
	__xmailtransport* pTransport,
	const xmailnetconfig* pConfig,
	double iDeadline,
	xcancel* pCancel
);



bool __xrtMailTransportTlsSend(
	__xmailtransport* pTransport,
	const void* pData,
	size_t iSize,
	double iDeadline,
	xcancel* pCancel
);



xnetbytes* __xrtMailTransportTlsRecv(
	__xmailtransport* pTransport,
	double iDeadline,
	xcancel* pCancel
);



bool __xrtMailTransportTlsClose(
	__xmailtransport* pTransport,
	double iDeadline
);



void __xrtMailTransportTlsDestroy(__xmailtransport* pTransport);
#endif

#endif

#endif
#endif


/* ========================================================================== */
/* internal: extlibs/xmail/src/internal/xrt_mail_auth.h */
/* ========================================================================== */

#if defined(XMAIL_FEATURE_MAIL_NET)
#ifndef XRT_INTERNAL_MAIL_AUTH_H
#define XRT_INTERNAL_MAIL_AUTH_H





#if defined(XMAIL_FEATURE_MAIL_NET)

bool __xrtMailAuthFieldValid(xstrview Text, bool bRejectSoh);



void __xrtMailAuthFree(char* sText, size_t iSize);



char* __xrtMailAuthEncode(
	const void* pData,
	size_t iSize,
	size_t* pEncodedSize
);



char* __xrtMailAuthPlain(
	xstrview AuthorizationId,
	xstrview Username,
	xstrview Secret,
	size_t* pEncodedSize
);



char* __xrtMailAuthXoauth2(
	xstrview Username,
	xstrview Secret,
	size_t* pEncodedSize
);



char* __xrtMailAuthOauthBearer(
	xstrview AuthorizationId,
	xstrview Secret,
	size_t* pEncodedSize
);

#endif

#endif
#endif
