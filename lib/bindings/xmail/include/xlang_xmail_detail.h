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
