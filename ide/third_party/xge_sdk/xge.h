#ifndef XGE_H
#define XGE_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>
#include "xge_config.h"
#include "extlibs/xrt/xrt_config.h"
#include "extlibs/xrt/xrt.h"
#include "xnative_transfer.h"

#ifndef TRUE
#define TRUE 1
#endif
#ifndef FALSE
#define FALSE 0
#endif

#define XGE_VERSION_MAJOR	3
#define XGE_VERSION_MINOR	0
#define XGE_VERSION_PATCH	0
#define XGE_FOUNDATION_API_REVISION 1u
/* Generated SDKs supply a public-header/configuration fingerprint. */
#ifndef XGE_BUILD_ABI_FINGERPRINT
#define XGE_BUILD_ABI_FINGERPRINT UINT64_C(0)
#endif
typedef struct xge_build_info_t {
    uint32_t size, api_major, api_minor, api_patch, foundation_revision, features;
    uint64_t abi_fingerprint;
} xge_build_info_t;

#if defined(XGE_BUILD_API_MAJOR) && XGE_BUILD_API_MAJOR != XGE_VERSION_MAJOR
#error "XGE headers and prebuilt SDK have different API versions; rebuild or select the matching SDK"
#endif

#if !defined(XGE_DEBUG) && !defined(XGE_RELEASE)
	#if defined(NDEBUG)
		#define XGE_RELEASE	1
	#else
		#define XGE_DEBUG	1
	#endif
#endif

#if !defined(XGE_DEBUGMODE)
	#define XGE_DEBUGMODE	0
#endif

#if XGE_DEBUGMODE
	#define XGE_HAS_DEBUGMODE	1
#else
	#define XGE_HAS_DEBUGMODE	0
#endif

#if defined(_WIN32) || defined(_WIN64)
	#if defined(XGE_DLL)
		#if defined(XGE_BUILD_DLL)
			#define XGE_API __declspec(dllexport)
		#else
			#define XGE_API __declspec(dllimport)
		#endif
	#else
		#define XGE_API
	#endif
#else
	#define XGE_API
#endif

#define XGE_INIT_WINDOW		0x0000
#define XGE_INIT_FULLSCREEN	0x0001
#define XGE_INIT_NOFRAME	0x0002
#define XGE_INIT_RESIZABLE	0x0004
#define XGE_INIT_HIGHDPI	0x0008
#define XGE_INIT_VSYNC		0x0010
#define XGE_INIT_OFFSCREEN	0x0020
#define XGE_INIT_ON_DEMAND	0x0040

#define XGE_RUN_GAME_LOOP	0
#define XGE_RUN_MANUAL		1

#define XGE_PLATFORM_BACKEND_NONE	0
#define XGE_PLATFORM_BACKEND_SOKOL	1
#define XGE_PLATFORM_BACKEND_MINIPROGRAM	2
#define XGE_PLATFORM_BACKEND_EGL	3
#define XGE_PLATFORM_BACKEND_WGL	4
#define XGE_PLATFORM_BACKEND_CUSTOM	100

#define XGE_GPU_BACKEND_NONE		0
#define XGE_GPU_BACKEND_OPENGL33	1
#define XGE_GPU_BACKEND_GLES30		2
#define XGE_GPU_BACKEND_WEBGL2		3
#define XGE_GPU_BACKEND_CUSTOM		100

#define XGE_UPDATE_VARIABLE	0
#define XGE_UPDATE_FIXED	1

#define XGE_LOG_TRACE	0
#define XGE_LOG_DEBUG	1
#define XGE_LOG_INFO	2
#define XGE_LOG_WARN	3
#define XGE_LOG_ERROR	4
#define XGE_LOG_FATAL	5
#define XGE_LOG_OFF	6

#define XGE_KEY_COUNT		512
#define XGE_KEY_SPACE		32
#define XGE_KEY_ESCAPE		256
#define XGE_KEY_ENTER		257
#define XGE_KEY_TAB			258
#define XGE_KEY_BACKSPACE	259
#define XGE_KEY_INSERT		260
#define XGE_KEY_DELETE		261
#define XGE_KEY_RIGHT		262
#define XGE_KEY_LEFT		263
#define XGE_KEY_DOWN		264
#define XGE_KEY_UP			265
#define XGE_KEY_PAGE_UP		266
#define XGE_KEY_PAGE_DOWN	267
#define XGE_KEY_HOME		268
#define XGE_KEY_END			269
#define XGE_KEY_F1			290
#define XGE_KEY_F2			291
#define XGE_KEY_F3			292
#define XGE_KEY_F4			293
#define XGE_KEY_F5			294
#define XGE_KEY_F6			295
#define XGE_KEY_F7			296
#define XGE_KEY_F8			297
#define XGE_KEY_F9			298
#define XGE_KEY_F10			299
#define XGE_KEY_F11			300
#define XGE_KEY_F12			301
#define XGE_KEY_F13			302
#define XGE_KEY_F14			303
#define XGE_KEY_F15			304
#define XGE_KEY_F16			305
#define XGE_KEY_F17			306
#define XGE_KEY_F18			307
#define XGE_KEY_F19			308
#define XGE_KEY_F20			309
#define XGE_KEY_F21			310
#define XGE_KEY_F22			311
#define XGE_KEY_F23			312
#define XGE_KEY_F24			313
#define XGE_KEY_F25			314
#define XGE_KEY_KP_ENTER		335
#define XGE_KEY_MENU		348
#define XGE_KEY_LEFT_SHIFT	340
#define XGE_KEY_LEFT_CONTROL	341
#define XGE_KEY_LEFT_ALT	342
#define XGE_KEY_LEFT_SUPER	343
#define XGE_KEY_RIGHT_SHIFT	344
#define XGE_KEY_RIGHT_CONTROL	345
#define XGE_KEY_RIGHT_ALT	346
#define XGE_KEY_RIGHT_SUPER	347
#define XGE_TEXT_MAX		32
#define XGE_TOUCH_MAX		8
#define XGE_GAMEPAD_MAX		4
#define XGE_GAMEPAD_BUTTON_COUNT	32
#define XGE_GAMEPAD_AXIS_COUNT	8
#define XGE_MOUSE_LEFT		0x01
#define XGE_MOUSE_RIGHT		0x02
#define XGE_MOUSE_MIDDLE	0x04
#define XGE_DIRTY_RECT_MAX	64
#define XGE_SCENE_STACK_MAX	16

#define XGE_PIXEL_RGBA8		1
#define XGE_PIXEL_A8		2
#define XGE_PIXEL_YUV420P	3

#define XGE_IMAGE_PREMULTIPLIED		0x0001
#define XGE_IMAGE_STRAIGHT_ALPHA	0x0002

#define XGE_TEXTURE_FALLBACK		0x0001
#define XGE_TEXTURE_UPLOAD_QUEUED	0x0002
/* Engine-owned storage metadata; public image coordinates remain top-left. */
#define XGE_TEXTURE_ORIGIN_BOTTOM_LEFT 0x0004
#define XGE_TEXTURE_RENDER_TARGET      0x0008
#define XGE_TEXTURE_COORDINATE_CONTRACT 2
/* Texture creation policy; zero/default selects cheap, exact channel packing.
 * These bits may also be combined with XGE_IMAGE_* in texture load flags. */
#define XGE_TEXTURE_COMPRESS_LOSSLESS 0x00000000u
#define XGE_TEXTURE_COMPRESS_NONE     0x10000000u
#define XGE_TEXTURE_COMPRESS_LOSSY    0x20000000u
#define XGE_TEXTURE_COMPRESS_MASK     0x30000000u

#define XGE_TEXTURE_STORAGE_RGBA8    1
#define XGE_TEXTURE_STORAGE_R8       2
#define XGE_TEXTURE_STORAGE_RG8      3
#define XGE_TEXTURE_STORAGE_RGB565   4
#define XGE_TEXTURE_STORAGE_RGB5_A1  5
#define XGE_TEXTURE_STORAGE_RGBA4    6
#define XGE_TEXTURE_STORAGE_YUV420P  7

/* Optional diagnostics; GPU bytes exclude driver padding and attachments.
 * Initialize iSize to sizeof(xge_texture_storage_info_t) before querying. */
typedef struct xge_texture_storage_info_t {
	uint32_t iSize;
	uint32_t iCompression;
	int iStorage;
	int bResident;
	uint64_t iGpuBytes;
	uint64_t iCpuBytes;
} xge_texture_storage_info_t;
#define XGE_FONT_FALLBACK			0x0001
#define XGE_FONT_SIZE_EM			0x0002
#define XGE_SOUND_FALLBACK			0x80000000u
#define XGE_SOUND_CLIP                  0x40000000u

#define XGE_RENDER_TARGET_WINDOW	0x0001
#define XGE_RENDER_TARGET_TEXTURE	0x0002
#define XGE_PASS_CLEAR_COLOR		0x0001

#define XGE_BUFFER_VERTEX		1
#define XGE_BUFFER_INDEX		2
#define XGE_BUFFER_UNIFORM		3

#define XGE_BUFFER_STATIC		1
#define XGE_BUFFER_DYNAMIC		2

#define XGE_FILTER_NEAREST		1
#define XGE_FILTER_LINEAR		2

#define XGE_WRAP_CLAMP			1
#define XGE_WRAP_REPEAT		2

#define XGE_BLEND_NONE			0
#define XGE_BLEND_ALPHA			1
#define XGE_BLEND_ADD			2
#define XGE_BLEND_MULTIPLY		3
#define XGE_BLEND_SCREEN		4
#define XGE_BLEND_CUSTOM		5
#define XGE_BLEND_DARKEN		6
#define XGE_BLEND_LIGHTEN		7
#define XGE_BLEND_OVERLAY		8
#define XGE_BLEND_COLOR_DODGE	9
#define XGE_BLEND_COLOR_BURN	10
#define XGE_BLEND_HARD_LIGHT	11
#define XGE_BLEND_SOFT_LIGHT	12
#define XGE_BLEND_DIFFERENCE	13
#define XGE_BLEND_EXCLUSION		14
#define XGE_BLEND_HUE			15
#define XGE_BLEND_SATURATION	16
#define XGE_BLEND_COLOR			17
#define XGE_BLEND_LUMINOSITY	18

#define XGE_MATERIAL_DEFAULT_BLEND	-1

/* Custom GLSL receives primary-native UVs. These helpers map those UVs to
 * independently oriented secondary samplers. Place after GLSL precision lines.
 * Uniforms are supplied automatically by xgeMaterialDraw / batch flush. */
#define XGE_GLSL_MATERIAL_UV \
	"uniform vec4 uTextureUVTransform;\n" \
	"uniform vec4 uTexture2UVTransform;\n" \
	"uniform vec4 uTexture3UVTransform;\n" \
	"vec2 xgeMaterialUV1(vec2 p){return p*uTextureUVTransform.xy+uTextureUVTransform.zw;}\n" \
	"vec2 xgeMaterialUV2(vec2 p){return p*uTexture2UVTransform.xy+uTexture2UVTransform.zw;}\n" \
	"vec2 xgeMaterialUV3(vec2 p){return p*uTexture3UVTransform.xy+uTexture3UVTransform.zw;}\n"
#define XGE_SHADER_DEFINE_MAX		8
#define XGE_SHADER_DEFINE_NAME_MAX	32

#define XGE_COORD_Y_DOWN	0
#define XGE_COORD_CENTER	1

#define XGE_CAMERA_ORTHO		0
#define XGE_CAMERA_PERSPECTIVE	1

#define XGE_DRAW_FLIP_X		0x0001
#define XGE_DRAW_FLIP_Y		0x0002
#define XGE_DRAW_SCREEN_SPACE	0x0004
/* Glyph-run painting only: keep fractional X origin; baseline still snaps. */
#define XGE_DRAW_TEXT_SUBPIXEL_X	0x0008
/* Explicit low-level/legacy escape hatch: source rectangles and UVs are native. */
#define XGE_DRAW_RAW_UV           0x0010
#define XGE_NINE_PATCH_STRETCH	0
#define XGE_NINE_PATCH_TILE		1

#define XGE_MESH_DYNAMIC	0x0001

#define XGE_SHAPE_EX_CMD_CLOSE		0
#define XGE_SHAPE_EX_CMD_MOVE_TO	1
#define XGE_SHAPE_EX_CMD_LINE_TO	2
#define XGE_SHAPE_EX_CMD_CUBIC_TO	3
#define XGE_SHAPE_EX_CMD_QUAD_TO	4
#define XGE_SHAPE_EX_FILL_NON_ZERO	0
#define XGE_SHAPE_EX_FILL_EVEN_ODD	1
#define XGE_SHAPE_EX_JOIN_MITER		0
#define XGE_SHAPE_EX_JOIN_ROUND		1
#define XGE_SHAPE_EX_JOIN_BEVEL		2
#define XGE_SHAPE_EX_CAP_BUTT		0
#define XGE_SHAPE_EX_CAP_ROUND		1
#define XGE_SHAPE_EX_CAP_SQUARE		2
#define XGE_SHAPE_EX_GRADIENT_USER_SPACE			0
#define XGE_SHAPE_EX_GRADIENT_OBJECT_BOUNDING_BOX	1
#define XGE_SHAPE_EX_GRADIENT_SPREAD_PAD		0
#define XGE_SHAPE_EX_GRADIENT_SPREAD_REFLECT	1
#define XGE_SHAPE_EX_GRADIENT_SPREAD_REPEAT		2
#define XGE_SHAPE_EX_PAINT_SOLID				0
#define XGE_SHAPE_EX_PAINT_LINEAR_GRADIENT		1
#define XGE_SHAPE_EX_PAINT_RADIAL_GRADIENT		2
#define XGE_SHAPE_EX_CLIP_INTERSECT			0
#define XGE_SHAPE_EX_CLIP_SUBTRACT			1
#define XGE_SHAPE_EX_MASK_NONE				0
#define XGE_SHAPE_EX_MASK_ALPHA				1
#define XGE_SHAPE_EX_MASK_INV_ALPHA			2
#define XGE_SHAPE_EX_MASK_LUMA				3
#define XGE_SHAPE_EX_MASK_INV_LUMA			4
#define XGE_SHAPE_EX_MASK_ADD				5
#define XGE_SHAPE_EX_MASK_SUBTRACT			6
#define XGE_SHAPE_EX_MASK_INTERSECT			7
#define XGE_SHAPE_EX_MASK_DIFFERENCE		8
#define XGE_SHAPE_EX_MASK_LIGHTEN			9
#define XGE_SHAPE_EX_MASK_DARKEN			10
#define XGE_SHAPE_EX_MASK_TARGET_NONE		0
#define XGE_SHAPE_EX_MASK_TARGET_SHAPE		1
#define XGE_SHAPE_EX_MASK_TARGET_SCENE		2
#define XGE_SHAPE_EX_SCENE_CHILD_SHAPE		1
#define XGE_SHAPE_EX_SCENE_CHILD_SCENE		2
#define XGE_SHAPE_EX_EFFECT_GAUSSIAN_BLUR	1
#define XGE_SHAPE_EX_EFFECT_DROP_SHADOW		2
#define XGE_SHAPE_EX_EFFECT_FILL			3
#define XGE_SHAPE_EX_EFFECT_TINT			4
#define XGE_SHAPE_EX_EFFECT_TRITONE			5
#define XGE_SHAPE_EX_BLUR_BOTH			0
#define XGE_SHAPE_EX_BLUR_HORIZONTAL		1
#define XGE_SHAPE_EX_BLUR_VERTICAL		2
#define XGE_SHAPE_EX_BORDER_DUPLICATE		0
#define XGE_SHAPE_EX_BORDER_WRAP			1

#define XGE_SHAPE_ROUND_RECT_AUTO	0
#define XGE_SHAPE_ROUND_RECT_SDF	1
#define XGE_SHAPE_ROUND_RECT_MESH	2

#define XGE_SHAPE_RENDER_AA_MESH	0
#define XGE_SHAPE_RENDER_SDF		1

#define XGE_SVG_ASPECT_ALIGN_MIN	0
#define XGE_SVG_ASPECT_ALIGN_MID	1
#define XGE_SVG_ASPECT_ALIGN_MAX	2
#define XGE_SVG_ASPECT_NONE		0
#define XGE_SVG_ASPECT_MEET		1
#define XGE_SVG_ASPECT_SLICE		2
#define XGE_SVG_PAINT_SHAPE		1
#define XGE_SVG_PAINT_TEXT		2
#define XGE_SVG_PAINT_SVG_IMAGE		3
#define XGE_SVG_PAINT_RASTER_IMAGE	4
#define XGE_SVG_PAINT_SCENE		5
#define XGE_SVG_PAINT_FILTER		6
#define XGE_SVG_PAINT_GROUP		7
#define XGE_SVG_PAINT_PICTURE		8

#define XGE_TEXT_ALIGN_LEFT		0x0000
#define XGE_TEXT_ALIGN_CENTER	0x0001
#define XGE_TEXT_ALIGN_RIGHT	0x0002
#define XGE_TEXT_ALIGN_TOP		0x0000
#define XGE_TEXT_ALIGN_MIDDLE	0x0010
#define XGE_TEXT_ALIGN_BOTTOM	0x0020
#define XGE_TEXT_CLIP			0x0100
#define XGE_TEXT_UNDERLINE		0x0200
#define XGE_TEXT_SCREEN_SPACE	0x0400

#define XGE_FONT_WEIGHT_THIN		100
#define XGE_FONT_WEIGHT_EXTRA_LIGHT	200
#define XGE_FONT_WEIGHT_LIGHT		300
#define XGE_FONT_WEIGHT_NORMAL		400
#define XGE_FONT_WEIGHT_MEDIUM		500
#define XGE_FONT_WEIGHT_SEMI_BOLD	600
#define XGE_FONT_WEIGHT_BOLD		700
#define XGE_FONT_WEIGHT_EXTRA_BOLD	800
#define XGE_FONT_WEIGHT_BLACK		900

#define XGE_FONT_SLANT_NORMAL	0
#define XGE_FONT_SLANT_ITALIC	1
#define XGE_FONT_SLANT_OBLIQUE	2

/* Platform font roles used by xgeFontLoadSystem(). */
#define XGE_SYSTEM_FONT_UI		0
#define XGE_SYSTEM_FONT_DOCUMENT	1
#define XGE_SYSTEM_FONT_MONOSPACE	2

#define XGE_FONT_STRETCH_NORMAL	100

#define XGE_TEXT_SHAPE_KERNING		0x0001
#define XGE_TEXT_SHAPE_EMOJI		0x0002
/* Shape one resolved directional item. Logical clusters remain ascending;
 * visual positions and cluster-leading caret advances are right-to-left. */
#define XGE_TEXT_SHAPE_RTL		0x0004
#define XGE_TEXT_SHAPE_DEFAULT		(XGE_TEXT_SHAPE_KERNING | XGE_TEXT_SHAPE_EMOJI)

#define XGE_GLYPH_POSITION_LINE_BREAK	0x0001

#define XGE_TEXT_ITEM_GLYPH		0
#define XGE_TEXT_ITEM_EMOJI		1

#define XGE_EMOJI_PRESENTATION_AUTO		0
#define XGE_EMOJI_PRESENTATION_COLOR		1
#define XGE_EMOJI_PRESENTATION_TEXT		2
#define XGE_EMOJI_PRESENTATION_DISABLED	3

#define XGE_EMOJI_LINE_STABLE	0
#define XGE_EMOJI_LINE_EXPAND	1

#define XGE_EMOJI_ENTRY_TEXT_DEFAULT	0x0001

#define XGE_TEXT_DECORATION_UNDERLINE	1
#define XGE_TEXT_DECORATION_OVERLINE	2
#define XGE_TEXT_DECORATION_STRIKE	3
#define XGE_TEXT_DECORATION_SQUIGGLE	4
#define XGE_TEXT_DECORATION_DOTTED	5
#define XGE_TEXT_DECORATION_DASHED	6
#define XGE_TEXT_DECORATION_USE_FONT_METRICS	0x0001
#define XGE_TEXT_DECORATION_SCREEN_SPACE		0x0002
#define XGE_TEXT_DECORATION_RANGE			0x0004

#define XGE_XRF_MAGIC			0x32465258u
#define XGE_XRF_VERSION_LEGACY	1
#define XGE_XRF_VERSION			2
#define XGE_XRF_PAGE_A8			1
#define XGE_XRF_PAGE_RGBA8		2
#define XGE_XRF_FLAG_KERNING	0x0001
#define XGE_XRF_FLAG_SOURCE_INFO	0x0002

#define XGE_AUDIO_SOUND		1
#define XGE_AUDIO_MUSIC		2
#define XGE_AUDIO_STREAM	3

#define XGE_ASYNC_PENDING		0
#define XGE_ASYNC_LOADING		1
#define XGE_ASYNC_READY		2
#define XGE_ASYNC_FAILED		3
#define XGE_ASYNC_CANCELLED	4

#define XGE_ASYNC_IMAGE		1
#define XGE_ASYNC_TEXTURE		2
#define XGE_ASYNC_FONT			3
#define XGE_ASYNC_SOUND		4

#define XGE_EVENT_NONE			0
#define XGE_EVENT_KEY_DOWN		1
#define XGE_EVENT_KEY_UP		2
#define XGE_EVENT_TEXT			3
#define XGE_EVENT_MOUSE_DOWN	4
#define XGE_EVENT_MOUSE_UP		5
#define XGE_EVENT_MOUSE_MOVE	6
#define XGE_EVENT_MOUSE_WHEEL	7
#define XGE_EVENT_TOUCH_BEGIN	8
#define XGE_EVENT_TOUCH_MOVE	9
#define XGE_EVENT_TOUCH_END		10
#define XGE_EVENT_TOUCH_CANCEL	11
#define XGE_EVENT_RESIZE		12
#define XGE_EVENT_QUIT			13
#define XGE_EVENT_IME_START		14
#define XGE_EVENT_IME_UPDATE	15
#define XGE_EVENT_IME_END		16
#define XGE_EVENT_IME_COMMIT	17
#define XGE_EVENT_GAMEPAD_CONNECTED	19
#define XGE_EVENT_GAMEPAD_DISCONNECTED	20
#define XGE_EVENT_IME_CANDIDATE_START	21
#define XGE_EVENT_IME_CANDIDATE_UPDATE	22
#define XGE_EVENT_IME_CANDIDATE_END	23
#define XGE_EVENT_MOUSE_LEAVE		24
#define XGE_EVENT_WINDOW_FOCUS		25
#define XGE_EVENT_WINDOW_BLUR		26
#define XGE_EVENT_MOUSE_CANCEL		27	/* Native capture lost before the mouse gesture ended. */

#define XGE_CURSOR_ARROW			0
#define XGE_CURSOR_IBEAM			1
#define XGE_CURSOR_HAND			2
#define XGE_CURSOR_RESIZE_EW		3
#define XGE_CURSOR_RESIZE_NS		4
#define XGE_CURSOR_RESIZE_NESW	5
#define XGE_CURSOR_RESIZE_NWSE	6
#define XGE_CURSOR_MOVE			7
#define XGE_CURSOR_NOT_ALLOWED		8

#define XGE_INPUT_EVENT_FLAG_REPEAT		0x00000001u
#define XGE_INPUT_EVENT_FLAG_NATIVE_IME	0x00000002u
#define XGE_INPUT_EVENT_FLAG_SYNTHETIC	0x00000004u

#define XGE_DRAG_EFFECT_NONE	0x00000000u
#define XGE_DRAG_EFFECT_COPY	0x00000001u
#define XGE_DRAG_EFFECT_MOVE	0x00000002u
#define XGE_DRAG_EFFECT_LINK	0x00000004u

#define XGE_DRAG_EVENT_NONE		0
#define XGE_DRAG_EVENT_ENTER		1
#define XGE_DRAG_EVENT_OVER		2
#define XGE_DRAG_EVENT_LEAVE		3
#define XGE_DRAG_EVENT_DROP		4
#define XGE_DRAG_EVENT_COMPLETE	5
#define XGE_DRAG_EVENT_CANCEL		6

#define XGE_DATA_FORMAT_TEXT_UTF8	"text/plain;charset=utf-8"
#define XGE_DATA_FORMAT_URI_LIST	"text/uri-list"
#define XGE_DATA_FORMAT_FILE_LIST	"application/x-xge-file-list;encoding=utf-8"
#define XGE_DATA_FORMAT_HTML		"text/html"

/* Windows IME presentation levels. Other platforms may expose only NATIVE. */
#define XGE_IME_MODE_NATIVE		0
#define XGE_IME_MODE_COMPOSITION	1
#define XGE_IME_MODE_FULL		2

/* Native IME display attribute for the current marked-text range. */
#define XGE_IME_ATTRIBUTE_NONE			0
#define XGE_IME_ATTRIBUTE_INPUT			1
#define XGE_IME_ATTRIBUTE_TARGET_CONVERTED	2
#define XGE_IME_ATTRIBUTE_CONVERTED		3
#define XGE_IME_ATTRIBUTE_TARGET_NOT_CONVERTED	4
#define XGE_IME_ATTRIBUTE_INPUT_ERROR		5
#define XGE_IME_ATTRIBUTE_FIXED_CONVERTED	6
#define XGE_IME_ATTRIBUTE_OTHER			7



#define XGE_KEY_MOD_SHIFT	0x0001
#define XGE_KEY_MOD_CTRL	0x0002
#define XGE_KEY_MOD_ALT		0x0004
#define XGE_KEY_MOD_SUPER	0x0008

#define XGE_GAMEPAD_A				0x00000001u
#define XGE_GAMEPAD_B				0x00000002u
#define XGE_GAMEPAD_X				0x00000004u
#define XGE_GAMEPAD_Y				0x00000008u
#define XGE_GAMEPAD_LEFT_SHOULDER	0x00000010u
#define XGE_GAMEPAD_RIGHT_SHOULDER	0x00000020u
#define XGE_GAMEPAD_BACK			0x00000040u
#define XGE_GAMEPAD_START			0x00000080u
#define XGE_GAMEPAD_LEFT_STICK		0x00000100u
#define XGE_GAMEPAD_RIGHT_STICK		0x00000200u
#define XGE_GAMEPAD_DPAD_UP		0x00000400u
#define XGE_GAMEPAD_DPAD_DOWN		0x00000800u
#define XGE_GAMEPAD_DPAD_LEFT		0x00001000u
#define XGE_GAMEPAD_DPAD_RIGHT		0x00002000u
#define XGE_GAMEPAD_GUIDE			0x00004000u


























#define XGE_TOUCH_NONE			0
#define XGE_TOUCH_BEGIN			1
#define XGE_TOUCH_MOVE			2
#define XGE_TOUCH_STATIONARY	3
#define XGE_TOUCH_END			4
#define XGE_TOUCH_CANCEL		5

#define XGE_COLOR_RGBA(r, g, b, a)	((((uint32_t)(r) & 0xFFu) << 24) | (((uint32_t)(g) & 0xFFu) << 16) | (((uint32_t)(b) & 0xFFu) << 8) | ((uint32_t)(a) & 0xFFu))
#define XGE_COLOR_GET_R(c)			(((uint32_t)(c) >> 24) & 0xFFu)
#define XGE_COLOR_GET_G(c)			(((uint32_t)(c) >> 16) & 0xFFu)
#define XGE_COLOR_GET_B(c)			(((uint32_t)(c) >> 8) & 0xFFu)
#define XGE_COLOR_GET_A(c)			((uint32_t)(c) & 0xFFu)

typedef enum xge_result_t {
/* 成功。 */
	XGE_OK = 0,
/* Pure lifecycle wait; never a callback failure. */
	XGE_STATUS_DEFERRED = 1,
/* 通用失败。 */
	XGE_ERROR = -1,
/* 参数非法（空指针/越界/零尺寸）。 */
	XGE_ERROR_INVALID_ARGUMENT = -2,
/* 引擎或对象尚未初始化。 */
	XGE_ERROR_NOT_INITIALIZED = -3,
/* 重复初始化。 */
	XGE_ERROR_ALREADY_INITIALIZED = -4,
/* 内存分配失败。 */
	XGE_ERROR_OUT_OF_MEMORY = -5,
/* 文件不存在。 */
	XGE_ERROR_FILE_NOT_FOUND = -6,
/* 能力或平台不支持。 */
	XGE_ERROR_UNSUPPORTED = -7,
/* 平台后端操作失败。 */
	XGE_ERROR_BACKEND_FAILED = -8,
/* GPU/驱动操作失败。 */
	XGE_ERROR_GPU_FAILED = -9,
/* 资源加载或解析失败。 */
	XGE_ERROR_RESOURCE_FAILED = -10,
/* 音频操作失败。 */
	XGE_ERROR_AUDIO_FAILED = -11,
/* 线程操作失败。 */
	XGE_ERROR_THREAD_FAILED = -12,
/* 输出缓冲不足（API 同时输出所需大小）。 */
	XGE_ERROR_BUFFER_TOO_SMALL = -13,
/* 目标条目不存在。 */
	XGE_ERROR_NOT_FOUND = -14,
/* 当前状态不允许该操作。 */
	XGE_ERROR_INVALID_STATE = -15,
/* A retained callback reported failure, including unavailable diagnostics. */
	XGE_ERROR_CALLBACK_FAILED = -16,
/* Active operation, collector claim or creator-thread admission blocks work. */
	XGE_ERROR_BUSY = -17
} xge_result_t;

typedef struct xge_error_info_t {
	uint32_t iSize;
	int iCode;
	int bRecoverable;
	const char* sSubsystem;
	const char* sOperation;
	const char* sMessage;
} xge_error_info_t;

typedef void (*xge_error_proc)(const xge_error_info_t* pError, void* pUser);

/* A native registration retains one real owner reference. Each invocation
 * retains an independent snapshot through the callback's complete C return.
 * Hold/Drop run outside publisher locks; false is a checked failure, even
 * without an allocated diagnostic. Global registrations are external roots
 * until explicitly cleared, not implicitly cycle-collected module fields.
 * Failed Hold acquires nothing. Drop consumes its one acquired reference on
 * both success and failure; a failed Drop must not be retried on that reference. */
typedef struct xge_callback_owner_t {
	xrtownershipref tReference;
	bool (*onHold)(const void*);
	bool (*onDrop)(const void*);
} xge_callback_owner_t;

typedef struct xge_desc_t {
/* 窗口客户区初始宽度（像素）。 */
	int iWidth;
/* 窗口客户区初始高度（像素）。 */
	int iHeight;
/* 窗口标题（UTF-8）。 */
	const char* sTitle;
/* XGE_INIT_* 组合；有效位 HIGHDPI/VSYNC/ON_DEMAND；FULLSCREEN/NOFRAME/RESIZABLE/OFFSCREEN 当前为占位未实现。 */
	int iFlags;
/* 运行模式：XGE_RUN_GAME_LOOP（默认）或 XGE_RUN_MANUAL 手动驱动。 */
	int iRunMode;
/* 目标帧率上限；0 表示不限制。 */
	int iTargetFPS;
/* 外部原生窗口句柄；NULL 时由引擎自建窗口。 */
	void* pNativeWindow;
/* 用户指针，透传到帧回调。 */
	void* pUser;
} xge_desc_t;

typedef struct xge_rect_t {
	float fX;
	float fY;
	float fW;
	float fH;
} xge_rect_t;

/* Integer framebuffer-pixel geometry. Rectangles use half-open bounds:
 * [iX, iX + iW) x [iY, iY + iH). */
typedef struct xge_point_i_t {
	int iX;
	int iY;
} xge_point_i_t;

typedef struct xge_size_i_t {
	int iW;
	int iH;
} xge_size_i_t;

typedef struct xge_rect_i_t {
	int iX;
	int iY;
	int iW;
	int iH;
} xge_rect_i_t;

typedef struct xge_edges_i_t {
	int iLeft;
	int iTop;
	int iRight;
	int iBottom;
} xge_edges_i_t;

typedef struct xge_vec2_t {
	float fX;
	float fY;
} xge_vec2_t;

typedef struct xge_vec3_t {
	float fX;
	float fY;
	float fZ;
} xge_vec3_t;

typedef struct xge_mat3_t {
	float m[9];
} xge_mat3_t;

typedef struct xge_mat4_t {
	float m[16];
} xge_mat4_t;

typedef struct xge_color_t {
	float fR;
	float fG;
	float fB;
	float fA;
} xge_color_t;

typedef struct xge_frame_stats_t {
	int iFrameCount;
	int iDrawCallCount;
	int iBatchCount;
	int iDirtyRectCount;
	float fFrameTimeMs;
	float fFrameTimeAvgMs;
	float fFrameTimeMaxMs;
} xge_frame_stats_t;

#if XGE_HAS_DEBUGMODE
typedef struct xge_debug_stats_t {
	xge_frame_stats_t tFrame;
	int iTextureCount;
	uint64_t iTextureMemoryBytes;
	int iFontCount;
	int iAudioCount;
	int iLastGLError;
} xge_debug_stats_t;
#endif

typedef struct xge_platform_backend_t {
	int iType;
	const char* sName;
	int (*init)(void* pUser);
	void (*unit)(void* pUser);
	int (*poll)(void* pUser);
	void (*present)(void* pUser);
	void* pUser;
} xge_platform_backend_t;

typedef struct xge_graphics_backend_t {
	int iType;
	const char* sName;
	int (*init)(void* pUser);
	void (*unit)(void* pUser);
	int (*begin)(void* pUser);
	int (*end)(void* pUser);
	void* pUser;
} xge_graphics_backend_t;

typedef struct xge_backend_info_t {
	int iType;
	const char* sName;
	uint32_t iCallbackMask;
} xge_backend_info_t;

#define XGE_BACKEND_CALLBACK_INIT     (1u << 0)
#define XGE_BACKEND_CALLBACK_UNIT     (1u << 1)
#define XGE_BACKEND_CALLBACK_POLL     (1u << 2)
#define XGE_BACKEND_CALLBACK_PRESENT  (1u << 3)
#define XGE_BACKEND_CALLBACK_BEGIN    (1u << 4)
#define XGE_BACKEND_CALLBACK_END      (1u << 5)

/* Immutable creator-thread snapshots. A snapshot copies the descriptor/name
 * and retains one independent owner for its callback payload/code. It does
 * not initialize/install a backend or dispatch its callbacks. The owner has
 * the ordinary Hold/Drop contract and must protect the complete return tail.
 * NULL/empty owners are reserved for externally guaranteed static C payloads.
 * Describe borrows its const result until the last real reference is released. */
typedef struct xge_platform_backend_ref_t* xge_platform_backend_ref;
typedef struct xge_graphics_backend_ref_t* xge_graphics_backend_ref;
/* Copy a platform descriptor and its name, holding the optional payload/code
 * owner once. Does not install or initialize the backend. On failure, a
 * non-NULL output is a retained cleanup obligation. */
XGE_API int xgePlatformBackendCreateOwned(xge_platform_backend_ref* output,const xge_platform_backend_t* descriptor,const xge_callback_owner_t* owner);
/* On the creator thread, share the same platform snapshot without another
 * callback-owner hold. Clears output on failure. */
XGE_API int xgePlatformBackendShareOwned(xge_platform_backend_ref backend,xge_platform_backend_ref* output);
/* On the creator thread, borrow the immutable platform descriptor while an
 * owned reference keeps the snapshot alive. Clears output on failure. */
XGE_API int xgePlatformBackendDescribe(xge_platform_backend_ref backend,const xge_platform_backend_t** output);
/* Release one platform snapshot reference. The final release drops its
 * callback owner on the creator thread. Retry only when consumed is false;
 * a failing owner drop can still consume the reference. */
XGE_API int xgePlatformBackendReleaseOwnerChecked(xge_platform_backend_ref backend,bool* consumed);
/* Release a platform snapshot without reporting consumption separately. Use
 * xgePlatformBackendReleaseOwnerChecked when deciding whether to retry. */
XGE_API int xgePlatformBackendReleaseChecked(xge_platform_backend_ref backend);
/* Borrow the platform snapshot's ownership-graph identity without retaining
 * it. NULL backend yields an empty reference. */
XGE_API xrtownershipref xgePlatformBackendOwnership(xge_platform_backend_ref backend);
/* Get the platform snapshot's static XRT hold/drop and collection adapter, or
 * NULL for a reference outside this family. */
XGE_API const xrtownershipadapterv1* xgePlatformBackendOwnershipAdapterV1(xrtownershipref ref);
/* Get the static platform snapshot readiness and claim-preparation hooks, or
 * NULL for a reference outside this family. */
XGE_API const xrtownershippreparationv1* xgePlatformBackendOwnershipPreparationV1(xrtownershipref ref);
/* Get the static platform snapshot busy-state probe for collection, or NULL
 * for a reference outside this family. */
XGE_API const xrtownershipquiescencev1* xgePlatformBackendOwnershipQuiescenceV1(xrtownershipref ref);
/* Get the static platform snapshot finish and checked-drop hooks, or NULL for
 * a reference outside this family. */
XGE_API const xrtownershipfinishv2* xgePlatformBackendOwnershipCompletionV2(xrtownershipref ref);
/* Get the static platform snapshot finalization hooks with an explicit
 * completion flag, or NULL for a reference outside this family. */
XGE_API const xrtownershipfinalizationv1* xgePlatformBackendOwnershipFinalizationV1(xrtownershipref ref);
/* Test whether ref is a platform snapshot that admits reads on this thread.
 * A foreign thread or a claimed or retiring snapshot is not ready. */
XGE_API bool xgePlatformBackendOwnershipReadReady(xrtownershipref ref);
/* Copy a graphics descriptor and its name, holding the optional payload/code
 * owner once. Does not install or initialize the backend. On failure, a
 * non-NULL output is a retained cleanup obligation. */
XGE_API int xgeGraphicsBackendCreateOwned(xge_graphics_backend_ref* output,const xge_graphics_backend_t* descriptor,const xge_callback_owner_t* owner);
/* On the creator thread, share the same graphics snapshot without another
 * callback-owner hold. Clears output on failure. */
XGE_API int xgeGraphicsBackendShareOwned(xge_graphics_backend_ref backend,xge_graphics_backend_ref* output);
/* On the creator thread, borrow the immutable graphics descriptor while an
 * owned reference keeps the snapshot alive. Clears output on failure. */
XGE_API int xgeGraphicsBackendDescribe(xge_graphics_backend_ref backend,const xge_graphics_backend_t** output);
/* The name borrows the corresponding immutable reference. */
XGE_API int xgePlatformBackendInfoGet(xge_platform_backend_ref backend,xge_backend_info_t* output);
/* On the creator thread, write the backend type and mask of supplied callbacks
 * (init/unit/begin/end), with a name borrowed from the snapshot. */
XGE_API int xgeGraphicsBackendInfoGet(xge_graphics_backend_ref backend,xge_backend_info_t* output);
/* Release one graphics snapshot reference. The final release drops its
 * callback owner on the creator thread. Retry only when consumed is false;
 * a failing owner drop can still consume the reference. */
XGE_API int xgeGraphicsBackendReleaseOwnerChecked(xge_graphics_backend_ref backend,bool* consumed);
/* Release a graphics snapshot without reporting consumption separately. Use
 * xgeGraphicsBackendReleaseOwnerChecked when deciding whether to retry. */
XGE_API int xgeGraphicsBackendReleaseChecked(xge_graphics_backend_ref backend);
/* Borrow the graphics snapshot's ownership-graph identity without retaining
 * it. NULL backend yields an empty reference. */
XGE_API xrtownershipref xgeGraphicsBackendOwnership(xge_graphics_backend_ref backend);
/* Get the graphics snapshot's static XRT hold/drop and collection adapter, or
 * NULL for a reference outside this family. */
XGE_API const xrtownershipadapterv1* xgeGraphicsBackendOwnershipAdapterV1(xrtownershipref ref);
/* Get the static graphics snapshot readiness and claim-preparation hooks, or
 * NULL for a reference outside this family. */
XGE_API const xrtownershippreparationv1* xgeGraphicsBackendOwnershipPreparationV1(xrtownershipref ref);
/* Get the static graphics snapshot busy-state probe for collection, or NULL
 * for a reference outside this family. */
XGE_API const xrtownershipquiescencev1* xgeGraphicsBackendOwnershipQuiescenceV1(xrtownershipref ref);
/* Get the static graphics snapshot finish and checked-drop hooks, or NULL for
 * a reference outside this family. */
XGE_API const xrtownershipfinishv2* xgeGraphicsBackendOwnershipCompletionV2(xrtownershipref ref);
/* Get the static graphics snapshot finalization hooks with an explicit
 * completion flag, or NULL for a reference outside this family. */
XGE_API const xrtownershipfinalizationv1* xgeGraphicsBackendOwnershipFinalizationV1(xrtownershipref ref);
/* Test whether ref is a graphics snapshot that admits reads on this thread.
 * A foreign thread or a claimed or retiring snapshot is not ready. */
XGE_API bool xgeGraphicsBackendOwnershipReadReady(xrtownershipref ref);

typedef struct xge_gpu_caps_t {
	int iBackend;
	int iMajorVersion;
	int iMinorVersion;
	int iMaxTextureSize;
	char sVendor[64];
	char sRenderer[128];
	char sVersion[64];
	char sShadingLanguage[64];
} xge_gpu_caps_t;

typedef struct xge_graphics_mapping_t {
	int iBackend;
	int bOpenGLCore;
	int bGLES;
	int bWebGL;
	int bVAO;
	int bFramebufferObject;
	int bDepthTexture;
	int bClientSideVertexArray;
	int iRGBA8InternalFormat;
	int iRGBAFormat;
	int iUnsignedByteType;
	char sShaderHeader[128];
} xge_graphics_mapping_t;

typedef struct xge_platform_caps_t {
	int iPlatformBackend;
	int iGraphicsBackend;
	char sPlatformName[64];
	char sGraphicsName[64];
	char sSokolTargetName[64];
	int bWindow;
	int bOffscreen;
	int bRenderTarget;
	int bPBuffer;
	int bSurfaceless;
	int bBoardLinux;
	int bMiniProgram;
	int bWASM;
	int bTouch;
	int bMouse;
	int bKeyboard;
	int bTextInput;
	int bGamepad;
	int bAudio;
	int bResourceProvider;
	int bThreadSafeSubmit;
	int bHighDPI;
	int bSokol;
	int bSokolWindows;
	int bSokolLinuxX11;
	int bSokolLinuxWayland;
	int bSokolMacOS;
	int bSokolAndroid;
	int bSokolIOS;
	int bSokolWeb;
	int bSokolGLCore;
	int bSokolGLES3;
	int bSokolD3D11;
	int bSokolMetal;
	int bSokolDummy;
} xge_platform_caps_t;

typedef struct xge_platform_runtime_t {
	int bRunning;
	int iWindowWidth;
	int iWindowHeight;
	int iFramebufferWidth;
	int iFramebufferHeight;
	float fDpiScale;
	int iKeyEventCount;
	int iTextEventCount;
	int iMouseEventCount;
	int iTouchEventCount;
	int iGamepadEventCount;
	int iResizeEventCount;
	int iQuitEventCount;
} xge_platform_runtime_t;

typedef struct xge_render_thread_caps_t {
	int bSupported;
	int bEnabled;
	int bWorkerDrain;
	int bGLContextOwned;
	int bAsyncFlush;
	int bCanUseWithCurrentContext;
} xge_render_thread_caps_t;

typedef struct xge_camera_t {
	xge_vec2_t tPosition;
	xge_vec2_t tScale;
	float fRotation;
	xge_rect_t tViewport;
	int iCoordinateMode;
	int iProjectionMode;
	float fFovY;
	float fNearZ;
	float fFarZ;
	float fPerspectiveDistance;
} xge_camera_t;

typedef struct xge_texture_t xge_texture_t;
typedef xge_texture_t* xge_texture;
typedef struct xge_render_target_t xge_render_target_t;
typedef xge_render_target_t* xge_render_target;
typedef struct xge_buffer_t xge_buffer_t;
typedef xge_buffer_t* xge_buffer;
typedef struct xge_pass_t xge_pass_t;
typedef xge_pass_t* xge_pass;
typedef struct xge_sprite_batch_t xge_sprite_batch_t;
typedef xge_sprite_batch_t* xge_sprite_batch;
typedef struct xge_shape_batch_t xge_shape_batch_t;
typedef xge_shape_batch_t* xge_shape_batch;
typedef struct xge_shape_ex_t xge_shape_ex_t;
typedef xge_shape_ex_t* xge_shape_ex;
typedef struct xge_shape_ex_path_measure_t xge_shape_ex_path_measure_t;
typedef xge_shape_ex_path_measure_t* xge_shape_ex_path_measure;
typedef struct xge_shape_ex_scene_t xge_shape_ex_scene_t;
typedef xge_shape_ex_scene_t* xge_shape_ex_scene;
typedef struct xge_svg_t xge_svg_t;
typedef xge_svg_t* xge_svg;
typedef struct xge_svg_cache_t* xge_svg_cache;
typedef struct xge_emoji_pack_t xge_emoji_pack_t;
typedef xge_emoji_pack_t* xge_emoji_pack;
/* Borrowed SVG paint handles remain valid until the owning SVG is cleared, reloaded, or destroyed. */
typedef struct xge_svg_draw_item_t* xge_svg_paint;
typedef int (*xge_svg_paint_visit_proc)(xge_svg_paint pPaint, void* pUser);
/* Address-stable, zero-initialized caller storage; never copy an attached link.
 * Paint observation does not retain its document. All access is serialized by
 * the caller. Clear/reload/destruction detach before invoking the callback and
 * before freeing paint storage. The callback may free its own link or unwatch
 * peers, must return normally, and must not use the invalidated paint. */
typedef void (*xge_svg_paint_invalidate_proc)(void* pUser);
typedef struct xge_svg_paint_watch_t {
	struct xge_svg_paint_watch_t* pNext;
	struct xge_svg_paint_watch_t** ppPrevious;
	xge_svg_paint_invalidate_proc onInvalidate;
	void* pUser;
} xge_svg_paint_watch_t;
typedef struct xge_shader_t xge_shader_t;
typedef xge_shader_t* xge_shader;
typedef struct xge_material_t xge_material_t;
typedef xge_material_t* xge_material;
typedef struct xge_shader_variant_t xge_shader_variant_t;
typedef xge_shader_variant_t* xge_shader_variant;
typedef struct xge_shader_variant_set_t xge_shader_variant_set_t;
typedef xge_shader_variant_set_t* xge_shader_variant_set;
typedef struct xge_mesh_t xge_mesh_t;
typedef xge_mesh_t* xge_mesh;
typedef struct xge_nine_patch_t xge_nine_patch_t;
typedef xge_nine_patch_t* xge_nine_patch;

typedef struct xge_draw_t {
	xge_texture pTexture;
	xge_rect_t tSrc;
	xge_rect_t tDst;
	xge_vec2_t tOrigin;
	float fRotation;
	uint32_t iColor;
	uint32_t iFlags;
} xge_draw_t;

struct xge_nine_patch_t {
	xge_texture pTexture;
	xge_rect_t tSrc;
	float fX1;
	float fY1;
	float fX2;
	float fY2;
	uint32_t iColor;
	int iMode;
	int bEasyMode;
};

/* Reusable nine-slice configuration. It does not hold a texture reference. */
typedef struct xge_nine_patch_style_t {
	xge_rect_t tSource;
	float fX1, fY1, fX2, fY2;
	uint32_t iColor;
	int iMode;
} xge_nine_patch_style_t;

typedef struct xge_vertex_t {
	float fX;
	float fY;
	float fZ;
	float fW;
	float fU;
	float fV;
	uint32_t iColor;
} xge_vertex_t;

typedef struct xge_shape_vertex_t {
	float fX;
	float fY;
	uint32_t iColor;
} xge_shape_vertex_t;

typedef struct xge_shape_round_rect_t {
	float fTopLeft;
	float fTopRight;
	float fBottomRight;
	float fBottomLeft;
} xge_shape_round_rect_t;

typedef struct xge_shape_ex_matrix_t {
	float fA;
	float fB;
	float fC;
	float fD;
	float fE;
	float fF;
} xge_shape_ex_matrix_t;

typedef struct xge_shape_ex_command_t {
	uint8_t iCommand;
} xge_shape_ex_command_t;

typedef struct xge_shape_ex_color_stop_t {
	float fOffset;
	uint32_t iColor;
} xge_shape_ex_color_stop_t;

typedef struct xge_shape_ex_scene_effect_t {
	int iType;
	uint32_t iColor;
	uint32_t iColor2;
	uint32_t iColor3;
	float fSigma;
	float fAngleDegrees;
	float fDistance;
	float fIntensity;
	int iDirection;
	int iBorder;
	int iQuality;
	int iBlend;
} xge_shape_ex_scene_effect_t;

typedef struct xge_shape_ex_scene_child_t {
	int iType;
	xge_shape_ex pShape;
	xge_shape_ex_scene pScene;
} xge_shape_ex_scene_child_t;

typedef int (*xge_shape_ex_scene_visit_proc)(const xge_shape_ex_scene_child_t* pPaint, void* pUser);

typedef int (*xge_shape_ex_draw_proc)(void* pUser, const xge_shape_ex_matrix_t* pParentMatrix);

typedef struct xge_sampler_t {
	int iMinFilter;
	int iMagFilter;
	int iWrapS;
	int iWrapT;
} xge_sampler_t;

struct xge_sprite_batch_t {
	xge_texture pTexture;
	int iCapacity;
	int iCount;
	uint32_t iFlags;
	void* pVertices;
};

typedef struct xge_pipeline_state_t {
	int iBlend;
	int bDepthTest;
	uint32_t iFlags;
} xge_pipeline_state_t;

struct xge_shader_t {
	int iRefCount;
	uint32_t iProgram;
	int iLocResolution;
	int iLocTexture;
	int iLocTexture2;
	int iLocTexture3;
	int iLocColor;
	int iLocTextureUVTransform[3];
	void* pBackend;
    void* _pStorageOwner; /* Native owned shader/variant allocation; never copy. */
};

typedef struct xge_shader_define_t {
	char sName[XGE_SHADER_DEFINE_NAME_MAX];
	int iValue;
} xge_shader_define_t;

struct xge_shader_variant_t {
	uint32_t iKey;
	xge_shader_t tShader;
	int iDefineCount;
	xge_shader_define_t arrDefines[XGE_SHADER_DEFINE_MAX];
	struct xge_shader_variant_t* pNext;
};

struct xge_shader_variant_set_t {
	char* sVertexSource;
	char* sFragmentSource;
	xge_shader_variant pVariants;
	int iCount;
};

struct xge_buffer_t {
	int iType;
	int iUsage;
	int iSize;
	uint32_t iBackendId;
	void* pData;
    bool _bOwnsRecord;
};

struct xge_material_t {
	xge_shader pShader;
	xge_texture pTexture;
	xge_texture pTexture2;
	xge_texture pTexture3;
	uint32_t iColor;
	xge_pipeline_state_t tPipeline;
    bool _bOwnsShader;
};

struct xge_mesh_t {
	int iVertexCount;
	int iIndexCount;
	uint32_t iFlags;
	uint32_t iVertexBufferId;
	uint32_t iIndexBufferId;
	void* pVertices;
	void* pIndices;
    bool _bOwnsRecord;
};

struct xge_shape_batch_t {
	uint32_t iColor;
	uint32_t iFlags;
	int iTriangleCount;
	int iTriangleCapacity;
	void* pVertices;
};

struct xge_texture_t {
	int iWidth;
	int iHeight;
	int iFormat;
	int iRefCount;
	uint32_t iFlags;
	uint32_t iBackendId;
	xge_sampler_t tSampler;
	void* pBackend;
};

/* NativeUV = LogicalUV * scale + offset. Logical (0,0) is the image top-left. */
typedef struct xge_texture_uv_transform_t {
	float fScaleU, fScaleV, fOffsetU, fOffsetV;
} xge_texture_uv_transform_t;

struct xge_render_target_t {
	int iWidth;
	int iHeight;
	uint32_t iFlags;
	uint32_t iFramebufferId;
	uint32_t iStencilRenderbufferId;
	xge_texture_t tTexture;
    int _iOwnerReferences; /* Positive only for native owned storage. */
    int _iActivePasses;
};

struct xge_pass_t {
	xge_render_target pTarget;
	uint32_t iClearFlags;
	uint32_t iClearColor;
	int iPrevWidth;
	int iPrevHeight;
	uint32_t iPrevFramebufferId;
	xge_camera_t tPrevCamera;
	int bPrevViewportEnabled;
	xge_rect_t tPrevViewportRect;
	int bPrevClipEnabled;
	xge_rect_t tPrevClipRect;
	int bActive;
    struct xge_pass_t* _pPrevious; /* Native LIFO identity; private while live. */
    bool _bOwnsRecord;
};

typedef struct xge_image_t {
	int iWidth;
	int iHeight;
	int iFormat;
	int iStride;
	void* pPixels;
	uint32_t iFlags;
} xge_image_t, *xge_image;

typedef struct xge_resource_t {
	void* pData;
	int iSize;
	int iProvider;
	void (*free)(void* pData, void* pUser);
	void* pUser;
} xge_resource_t;

/* A callback-scoped, transactional output. Set copies the exact byte span once;
 * failure leaves the previous output intact and poisons this invocation. Do
 * not copy or retain this record after the provider returns. */
typedef struct xge_resource_output_t {
	void* pData;
	int iSize;
	int _iStatus;
} xge_resource_output_t;
typedef int (*xge_resource_read_owned_proc)(const xstrview* pPath,
    xge_resource_output_t* pOutput,void* pUser);

typedef struct xge_resource_provider_t {
	const char* sScheme;
	int (*load)(const char* sURI, void** ppData, int* pSize, void* pUser);
	void (*free)(void* pData, void* pUser);
	void* pUser;
} xge_resource_provider_t;

typedef void* (*xge_xpack_read_proc)(void* pPack, const char* sPath, uint64_t* pSize, void* pUser);
typedef void (*xge_xpack_free_proc)(void* pData, void* pUser);

typedef struct xge_xpack_provider_t {
	void* pPack;
	const char* sRoot;
	xge_xpack_read_proc read;
	xge_xpack_free_proc free;
	void* pUser;
} xge_xpack_provider_t;

typedef struct xge_miniprogram_desc_t {
/* 宿主画布对象（平台透传）。 */
	void* pCanvas;
/* 宿主 WebGL2 上下文。 */
	void* pWebGLContext;
/* 画布逻辑宽度。 */
	int iWidth;
/* 画布逻辑高度。 */
	int iHeight;
/* 设备像素比（逻辑坐标到物理像素）。 */
	float fDevicePixelRatio;
/* 用户指针透传。 */
	void* pUser;
} xge_miniprogram_desc_t;

typedef struct xge_miniprogram_touch_t {
	uint64_t iId;
	/* Window coordinates; XGE converts them to framebuffer pixels using DPR. */
	float fX;
	float fY;
	float fForce;
} xge_miniprogram_touch_t;

typedef struct xge_miniprogram_bridge_t {
	int (*request_frame)(void* pUser);
	int (*load_resource)(const char* sURI, void** ppData, int* pSize, void* pUser);
	void (*free_resource)(void* pData, void* pUser);
	/* Synchronous. pData is borrowed for this callback and must be copied if retained. */
	int (*audio_command)(int iCommand, int iHandle, const void* pData, int iSize, void* pUser);
	void* pUser;
} xge_miniprogram_bridge_t;

/* One immutable, owned callback group. The counted payload and resource
 * arguments are borrowed until their callback returns. */
typedef struct xge_miniprogram_owned_bridge_t {
	int (*request_frame)(void* pUser);
	xge_resource_read_owned_proc load_resource;
	int (*audio_command)(int iCommand, int iHandle, const xbytesview* pData, void* pUser);
	void* pUser;
} xge_miniprogram_owned_bridge_t;

typedef struct xge_egl_desc_t {
/* 原生显示句柄（EGL NativeDisplayType）。 */
	void* pNativeDisplay;
/* 原生窗口句柄；离屏模式可为 NULL。 */
	void* pNativeWindow;
/* 目标表面宽度（像素）。 */
	int iWidth;
/* 目标表面高度（像素）。 */
	int iHeight;
/* 使用 PBuffer 离屏表面。 */
	int bPBuffer;
/* 使用 Surfaceless 离屏（无表面）。 */
	int bSurfaceless;
/* 嵌入式 Linux 板级模式。 */
	int bBoardLinux;
/* 用户指针透传。 */
	void* pUser;
} xge_egl_desc_t;

typedef struct xge_egl_caps_t {
	int bCompiled;
	int bOffscreen;
	int bPBuffer;
	int bSurfaceless;
	int bNativeWindow;
	int bBoardLinux;
	int iLastError;
	char sBackendName[64];
	char sLastStage[64];
} xge_egl_caps_t;

typedef struct xge_egl_context_t {
	int bInitialized;
/* Native cleanup is still owed, including after a failed startup. Retry
 * xgeEGLUnitChecked before reinitializing or discarding this caller-owned record. */
	int bCleanupPending;
	int bPBuffer;
	int bSurfaceless;
	int bBoardLinux;
	int iWidth;
	int iHeight;
	void* pDisplay;
	void* pConfig;
	void* pSurface;
	void* pContext;
	void* pUser;
	int iLastError;
	char sLastStage[64];
} xge_egl_context_t;

/* Exclusive, creator-thread graphics context; all lifecycle state is private.
 * RenderTarget/Pass are independent owned resources used with this context. */
typedef struct xge_graphics_context_t* xge_graphics_context;
typedef struct xge_graphics_context_info_t {
    uint32_t size;
    int width,height,backend;
    bool surfaceless,current,graphicsReady;
    uint64_t otherResources;
} xge_graphics_context_info_t;

/* Explicit creator-thread frame driver over immutable owned backend snapshots.
 * Cleanup reports consumption independently of status: false preserves the
 * exact obligation for retry; true consumes it even when status reports error.
 * A release callback must handle partial backend initialization as well. */
typedef struct xge_host_session_t* xge_host_session;
typedef struct xge_host_release_result_t {int status;bool consumed;} xge_host_release_result_t;
typedef struct xge_host_context_hooks_t {
    int (*makeCurrent)(void* pUser);
    /* 1=current, 0=displaced; negative values report an error. */
    int (*isCurrent)(void* pUser);
    /* Optional custom resolver, borrowed name for this call only. NULL uses
     * the native system GL/GLES library, owned by the session. */
    void* (*getProcAddress)(const char* name,void* pUser);
    xge_host_release_result_t (*release)(void* pUser);
    void* pUser;
} xge_host_context_hooks_t;
typedef struct xge_host_session_desc_t {
    uint32_t size;
    int width,height; /* framebuffer pixels; camera uses these dimensions */
    float dpiScale;
    uint32_t framebuffer;
} xge_host_session_desc_t;
typedef struct xge_host_session_info_t {
    uint32_t size;
    int width,height,backend;
    bool graphicsReady,frameOpen,presentPending,running,closing;
    uint64_t otherResources;
} xge_host_session_info_t;

typedef struct xge_offscreen_t {
	int iWidth;
	int iHeight;
	xge_egl_context_t tEGL;
	xge_render_target_t tTarget;
	int bActive;
	int bEGLContext;
	int bFallbackRenderTarget;
} xge_offscreen_t, *xge_offscreen;

typedef struct xge_async_request_t xge_async_request_t;
typedef xge_async_request_t* xge_async_request;
typedef void (*xge_async_proc)(xge_async_request pRequest, void* pUser);

typedef struct xge_sound_t {
	int iRefCount;
	int iType;
	uint32_t iFlags;
	void* pBackend;
} xge_sound_t, *xge_sound;

typedef struct xge_music_t {
	int iRefCount;
	int iType;
	uint32_t iFlags;
	void* pBackend;
} xge_music_t, *xge_music;

typedef struct xge_stream_t {
	int iRefCount;
	int iType;
	uint32_t iFlags;
	void* pBackend;
} xge_stream_t, *xge_stream;

typedef struct xge_audio_group_t {
	float fVolume;
	void* pBackend;
} xge_audio_group_t, *xge_audio_group;

typedef struct xge_audio_clip xge_audio_clip;
typedef struct xge_audio_clip_info_t {
    uint32_t channels, sample_rate;
    uint64_t frames, bytes;
} xge_audio_clip_info_t;
typedef struct xge_audio_clip_decode_t {
    const void *data;
    size_t bytes;
    uint64_t max_decoded_bytes; /* 0: 64 MiB; maximum 512 MiB. */
    int (*cancelled)(void *user); /* Optional; polled between decoder reads. */
    void *user;
} xge_audio_clip_decode_t;
typedef struct xge_sound_clip_desc_t {
    xge_audio_clip *clip;
    uint64_t first_frame, frame_count; /* 0 count: remainder of clip. */
    int spatial; /* 0 disables engine spatialization. */
    xge_audio_group group; /* Its backend is retained by each created sound. */
} xge_sound_clip_desc_t;

typedef struct xge_audio_listener_t {
	xge_vec3_t tPosition;
	xge_vec3_t tForward;
	xge_vec3_t tUp;
} xge_audio_listener_t;

struct xge_async_request_t {
	int iType;
	int iStatus;
	int iResult;
	float fProgress;
	void* pTarget;
	char* sURI;
	xge_async_proc onComplete;
	void* pUser;
	void* pThread;
	uint32_t iFlags;
	float fSize;
	int bCancel;
	int bThreaded;
	int bCallbackPending;
	/* Private worker result. It is consumed and freed by xgeAsyncPoll(). */
	void* pPayload;
};

/* Creator-thread owned load; worker output is private until Poll. No caller
 * target pointer is retained. Empty construction permits callback registration
 * before Start, including providers which complete synchronously. */
typedef struct xge_async_owned_t* xge_async_owned;
typedef struct xge_async_load_info_t {
    uint32_t size;
    int kind;
    int status;
    int result;
    float progress;
    bool hasResult;
    bool cancelRequested;
    bool threaded;
} xge_async_load_info_t;

typedef struct xge_font_t xge_font_t;
typedef xge_font_t* xge_font;
typedef struct xge_font_face_t* xge_font_face;
typedef struct xge_font_family_t* xge_font_family;

typedef struct xge_font_face_desc_t {
/* 结构体大小（sizeof，ABI 校验用）；置零初始化后填写。 */
	uint32_t iSize;
/* TTC 集合内的字体索引（单文件为 0）。 */
	int iFaceIndex;
/* 可选加载标志位。 */
	uint32_t iFlags;
} xge_font_face_desc_t;

typedef struct xge_font_instance_desc_t {
/* 结构体大小（sizeof，ABI 校验用）。 */
	uint32_t iSize;
/* 像素字号。 */
	float fPixelSize;
/* 缩放/渲染标志位。 */
	uint32_t iFlags;
} xge_font_instance_desc_t;

typedef struct xge_system_font_desc_t {
/* Structure size (sizeof, for ABI validation). */
	uint32_t iSize;
/* XGE_SYSTEM_FONT_* role. */
	int iRole;
/* Pixel size. Zero asks the platform for its configured default size. */
	float fPixelSize;
/* OpenType weight (100..900). Zero selects the platform default. */
	int iWeight;
/* XGE_FONT_SLANT_* value. Zero selects normal/platform default. */
	int iSlant;
/* Optional borrowed BCP-47 language tag; NULL uses the current locale. */
	const char* sLanguage;
/* Reserved for future matching options; must be zero. */
	uint32_t iFlags;
} xge_system_font_desc_t;

typedef struct xge_font_face_info_t {
	uint32_t iSize;
	int iFaceIndex;
	int iWeight;
	int iStretch;
	int iSlant;
	uint64_t iSourceHash;
	uint32_t iFlags;
} xge_font_face_info_t;

typedef struct xge_font_metrics_t {
	uint32_t iSize;
	float fPixelSize;
	float fAscent;
	float fDescent;
	float fLineGap;
	float fLineHeight;
	float fUnderlinePosition;
	float fUnderlineThickness;
	float fStrikePosition;
	float fStrikeThickness;
} xge_font_metrics_t;

typedef struct xge_font_cache_stats_t {
	uint32_t iSize;
	uint32_t iGlyphCount;
	uint32_t iCodepointCount;
	uint32_t iBucketCount;
	uint32_t iAtlasPageCount;
	uint64_t iAtlasCpuBytes;
	uint64_t iAtlasGpuBytes;
} xge_font_cache_stats_t;

typedef struct xge_glyph_metrics_t {
	uint32_t iCodepoint;
	int iGlyph;
	float fAdvanceX;
	float fLeftSideBearing;
	float fX0;
	float fY0;
	float fX1;
	float fY1;
} xge_glyph_metrics_t;

typedef struct xge_glyph_bitmap_t {
	uint32_t iCodepoint;
	int iWidth;
	int iHeight;
	int iStride;
	int iOffsetX;
	int iOffsetY;
	int iFormat;
	void* pPixels;
} xge_glyph_bitmap_t;

/* Immutable, independently retained raster output. Raw bitmap records above
 * keep their existing caller-owned storage contract. */
typedef struct xge_glyph_bitmap_resource_t* xge_glyph_bitmap_resource;
typedef struct xge_glyph_bitmap_info_t {
 uint32_t iSize,iCodepoint;
 int iWidth,iHeight,iStride,iOffsetX,iOffsetY,iFormat;
 size_t iBytes;
} xge_glyph_bitmap_info_t;

typedef struct xge_glyph_t {
	uint32_t iCodepoint;
	int iGlyph;
	int iPage;
	int iX;
	int iY;
	int iWidth;
	int iHeight;
	float fOffsetX;
	float fOffsetY;
	float fAdvanceX;
} xge_glyph_t;

typedef struct xge_glyph_atlas_t {
	int iPageWidth;
	int iPageHeight;
	int iPageCount;
	int iFormat;
	void* pPages;
} xge_glyph_atlas_t;

struct xge_font_t {
	int iRefCount;
	float fSize;
	float fScale;
	float fAscent;
	float fDescent;
	float fLineGap;
	float fLineHeight;
	uint32_t iFlags;
	void* pData;
	int iDataSize;
	void* pBackend;
	xge_font pFallback;
	xge_glyph_atlas_t tAtlas;
	void* pGlyphs;
};

typedef struct xge_xrf_header_t {
	uint32_t iMagic;
	uint16_t iVersion;
	uint16_t iHeaderSize;
	uint32_t iFlags;
	uint32_t iGlyphCount;
	uint32_t iPageCount;
	uint32_t iRangeCount;
	uint32_t iKerningCount;
	float fAscent;
	float fDescent;
	float fLineGap;
	float fLineHeight;
	uint32_t iGlyphOffset;
	uint32_t iPageOffset;
	uint32_t iRangeOffset;
	uint32_t iKerningOffset;
	uint32_t iPixelOffset;
} xge_xrf_header_t;

typedef struct xge_xrf_range_t {
	uint32_t iFirstCodepoint;
	uint32_t iCount;
} xge_xrf_range_t;

typedef struct xge_xrf_glyph_t {
	uint32_t iCodepoint;
	uint16_t iPage;
	uint16_t iGlyph;
	uint16_t iX;
	uint16_t iY;
	uint16_t iWidth;
	uint16_t iHeight;
	float fOffsetX;
	float fOffsetY;
	float fAdvanceX;
} xge_xrf_glyph_t;

typedef struct xge_xrf_page_t {
	uint16_t iWidth;
	uint16_t iHeight;
	uint16_t iFormat;
	uint16_t iReserved;
	uint32_t iPixelOffset;
	uint32_t iPixelSize;
} xge_xrf_page_t;

typedef struct xge_xrf_kerning_t {
	uint32_t iLeftCodepoint;
	uint32_t iRightCodepoint;
	float fAdvanceX;
} xge_xrf_kerning_t;

typedef struct xge_xrf_header_v2_t {
	xge_xrf_header_t tBase;
	uint64_t iSourceHash;
	float fPixelSize;
	int32_t iFaceIndex;
	int32_t iWeight;
	int32_t iStretch;
	int32_t iSlant;
	float fUnderlinePosition;
	float fUnderlineThickness;
	float fStrikePosition;
	float fStrikeThickness;
} xge_xrf_header_v2_t;

typedef struct xge_glyph_position_t {
	uint32_t iCodepoint;
	uint32_t iCluster;
	int iGlyph;
	uint32_t iFlags;
	xge_font pFont;
	float fAdvanceX;
	float fOffsetX;
	float fOffsetY;
	uint32_t iClusterEnd;
	uint32_t iItemKind;
	uint32_t iEmojiId;
	float fEmojiWidth;
	float fEmojiHeight;
	float fVisualX; /* Physical pen X within its line, before glyph offsets. */
} xge_glyph_position_t;

/* Interior Unicode-grapheme stops, measured from their cluster's leading edge.
 * OpenType GDEF positions are preferred; otherwise stops divide its advance
 * equally. UTF-8 offsets are in strictly increasing logical source order. */
typedef struct xge_glyph_caret_t {
	uint32_t iTextOffset;
	float fAdvance;
} xge_glyph_caret_t;

typedef struct xge_glyph_run_t {
	uint32_t iSize;
	uint32_t iFlags;
	int iTextSize;
	int iGlyphCount;
	xge_glyph_position_t* pGlyphs;
	float fWidth;
	float fHeight;
	float fAscent;
	float fDescent;
	float fLineHeight;
	void* pBackend;
	int iCaretCount;
	xge_glyph_caret_t* pCarets; /* Owned by this run; GlyphRunFree releases it. */
} xge_glyph_run_t;

typedef struct xge_text_paint_span_t {
	uint32_t iSize;
	int iStart;
	int iEnd;
	uint32_t iColor;
} xge_text_paint_span_t;

typedef struct xge_text_shape_desc_t {
/* 结构体大小（sizeof，ABI 校验用）。 */
	uint32_t iSize;
/* 用于整形的字体实例。 */
	xge_font pFont;
/* UTF-8 文本起点。 */
	const char* sText;
/* 文本字节长度；-1 为 NUL 结尾，0 表示空片段。 */
	int iTextSize;
/* XGE_TEXT_SHAPE_KERNING/EMOJI/RTL 组合。 */
	uint32_t iFlags;
/* emoji 包；NULL 用全局默认。 */
	xge_emoji_pack pEmojiPack;
/* emoji 展示策略（文本/彩色）。 */
	int iEmojiPresentation;
/* emoji 与文本基线对齐策略。 */
	int iEmojiLinePolicy;
/* emoji 相对字号缩放。 */
	float fEmojiScale;
/* 有效的完整段落 UTF-8 上下文；NULL 使用 sText。本次调用借用，不保存在输出中。 */
	const char* sContext;
/* 上下文字节数；-1 为 NUL 结尾。提供上下文时须包含当前片段的原字节。 */
	int iContextSize;
/* 当前片段在上下文内的字节偏移；返回的 cluster/caret 仍以片段起点为零。 */
	int iContextOffset;
/* 已解析的 ISO 15924 脚本 tag（四个 ASCII 字母，大端）；0 从完整上下文解析。 */
	uint32_t iScript;
/* NUL 结尾的 BCP 47 tag，最多 255 字节；校验语法而非注册表。NULL 使用 und。 */
	const char* sLanguage;
} xge_text_shape_desc_t;

typedef struct xge_emoji_metrics_t {
	uint32_t iSize;
	float fAdvanceEm;
	float fWidthEm;
	float fHeightEm;
	float fBaselineRatio;
	uint32_t iFlags;
} xge_emoji_metrics_t;

typedef struct xge_emoji_match_t {
	uint32_t iSize;
	uint32_t iEmojiId;
	int iTextSize;
	xge_emoji_metrics_t tMetrics;
} xge_emoji_match_t;

typedef struct xge_text_decoration_t {
	uint32_t iSize;
	int iType;
	uint32_t iColor;
	uint32_t iFlags;
	int iStart;
	int iEnd;
	float fThickness;
	float fOffset;
	float fAmplitude;
	float fWavelength;
	float fPhase;
} xge_text_decoration_t;


typedef struct xge_event_t {
	int iType;
	int iParam1;
	int iParam2;
	float fX;
	float fY;
	float fDX;
	float fDY;
	uint64_t iPointerId;
	uint32_t iCodepoint;
	double fTime;
	void* pData;
} xge_event_t;

typedef struct xge_data_object_t xge_data_object_t;
typedef xge_data_object_t* xge_data_object;

typedef int (*xge_data_provider_proc)(const char* sFormat, void* pOutput,
	size_t iCapacity, size_t* pOutputSize, void* pUser);
typedef void (*xge_data_provider_free_proc)(void* pUser);

/* Callback-period bounded output; underscore fields are private and the
 * size fields are readonly in safe bindings. Never retain this stack view. */
typedef struct xge_data_output_t {
    const void* _pSelf;
    void* _pDestination;
    size_t iCapacity;
    size_t iRequired;
} xge_data_output_t;
typedef int (*xge_data_provider_owned_proc)(const xstrview* pFormat,
    xge_data_output_t* pOutput,void* pUser);


typedef struct xge_drag_drop_caps_t {
	uint32_t iSize;
	int bNativeDragIn;
	int bNativeDragOut;
	int bCustomFormats;
	int bInternalOnly;
} xge_drag_drop_caps_t;

typedef struct xge_drag_event_t {
	uint32_t iSize;
	int iType;
	uint64_t iSequence;
	double fTime;
	float fX;
	float fY;
	uint32_t iModifiers;
	uint32_t iAllowedEffects;
	uint32_t iSuggestedEffect;
	uint32_t iEffect;
	xge_data_object pData;
} xge_drag_event_t;

typedef uint32_t (*xge_drag_event_proc)(const xge_drag_event_t* pEvent,
	void* pUser);
/* Checked delivery separates callback status from the negotiated effect.
 * Zero succeeds; negative status fails; positive nonzero is CALLBACK_FAILED.
 * The effect is published only after successful callback and owner cleanup. */
typedef int (*xge_drag_event_checked_proc)(const xge_drag_event_t* pEvent,
    uint32_t* pEffect,void* pUser);

typedef struct xge_scene_t xge_scene_t;
typedef xge_scene_t* xge_scene;
typedef int (*xge_scene_lifecycle_proc)(xge_scene pScene);
typedef int (*xge_scene_event_proc)(xge_scene pScene, const xge_event_t* pEvent);
typedef int (*xge_scene_update_proc)(xge_scene pScene, float fDelta);
typedef int (*xge_scene_draw_proc)(xge_scene pScene);

/* Managed scenes are opaque shared objects. Stack slots retain a real owner;
 * callback slots retain and trace their supplied owners. Raw scene records
 * above retain their separate caller-owned C contract. */
typedef struct xge_scene_owned_t* xge_scene_owned;
typedef int (*xge_scene_owned_event_proc)(const xge_event_t* event,void* user);
typedef int (*xge_scene_owned_update_proc)(float delta,void* user);

struct xge_scene_t {
	void* pUser;
	xge_scene_lifecycle_proc onEnter;
	xge_scene_lifecycle_proc onLeave;
	xge_scene_lifecycle_proc onPause;
	xge_scene_lifecycle_proc onResume;
	xge_scene_event_proc onEvent;
	xge_scene_update_proc onUpdate;
	xge_scene_draw_proc onDraw;
	xge_scene_lifecycle_proc onFree;
	int bEntered;
	int bPaused;
};

typedef struct xge_ime_event_t {
	uint32_t iSize;
	int iType;
	const char* sText;
	int iTextSize;
	int iCursor;
	int iSelectStart;
	int iSelectEnd;
	int bReplacementRange;
	int iReplacementStart;
	int iReplacementEnd;
	int iAttribute;
} xge_ime_event_t;

/* Counted metadata for the legacy IME queue. The sequence identifies the
 * same event in the ordered input queue. Text offsets are UTF-8 bytes. */
typedef struct xge_ime_event_info_t {
	uint32_t iSize;
	int iType;
	uint64_t iSequence;
	int iTextSize;
	int iCursor;
	int iSelectStart;
	int iSelectEnd;
	int bReplacementRange;
	int iReplacementStart;
	int iReplacementEnd;
	int iAttribute;
} xge_ime_event_info_t;

/*
 * Ordered input event delivered on the platform UI thread.
 * Events keep their native arrival order and are consumed in the same frame.
 * Pointer fX/fY and unlocked pointer fDX/fDY use framebuffer pixels, matching
 * xgeGetWidth()/xgeGetHeight(). Wheel fDX/fDY remain device scroll units.
 * iModifiers is the event-time XGE_KEY_MOD_* snapshot for key, text, mouse,
 * and native touch events. Sources without modifier support set it to zero.
 * Synthetic pointer events posted by xgeInputEventPost use the same contract.
 * sText remains valid until the next xgeInputEventGet call or xgeUnit.
 */
typedef struct xge_input_event_t {
	uint32_t iSize;
	int iType;
	uint32_t iFlags;
	uint64_t iSequence;
	double fTime;
	int iKey;
	int iNativeKey;
	int iScanCode;
	uint32_t iModifiers;
	uint64_t iPointerId;
	int iButton;
	uint32_t iButtons;
	float fX;
	float fY;
	float fDX;
	float fDY;
	uint32_t iCodepoint;
	const char* sText;
	int iTextSize;
	int iCursor;
	int iSelectStart;
	int iSelectEnd;
	int bReplacementRange;
	int iReplacementStart;
	int iReplacementEnd;
	int iAttribute;
} xge_input_event_t;

/* Pointer-free event metadata. The text is passed separately as exact bytes. */
typedef struct xge_input_event_info_t {
	uint32_t iSize;
	int iType;
	uint32_t iFlags;
	uint64_t iSequence;
	double fTime;
	int iKey;
	int iNativeKey;
	int iScanCode;
	uint32_t iModifiers;
	uint64_t iPointerId;
	int iButton;
	uint32_t iButtons;
	float fX;
	float fY;
	float fDX;
	float fDY;
	uint32_t iCodepoint;
	int iTextSize;
	int iCursor;
	int iSelectStart;
	int iSelectEnd;
	int bReplacementRange;
	int iReplacementStart;
	int iReplacementEnd;
	int iAttribute;
} xge_input_event_info_t;

#define XGE_INPUT_READ_EMPTY 0
#define XGE_INPUT_READ_READY 1
#define XGE_INPUT_READ_NEED_BUFFER 2

/*
 * Snapshot supplied by the focused text control to the native IME backend.
 * Text and selection offsets use UTF-8 bytes. The backend copies the data
 * during onSnapshot; the pointers do not need to remain valid afterwards.
 */
typedef struct xge_ime_text_snapshot_t {
	uint32_t iSize;
	const char* sText;
	int iTextSize;
	int iSelectionStart;
	int iSelectionEnd;
	int iDocumentOffset;
	int iDocumentSize;
	uint32_t iRevision;
} xge_ime_text_snapshot_t;

typedef int (*xge_ime_text_snapshot_proc)(void* pUser, xge_ime_text_snapshot_t* pSnapshot);

typedef struct xge_ime_text_client_t {
	uint32_t iSize;
	xge_ime_text_snapshot_proc onSnapshot;
	void* pUser;
} xge_ime_text_client_t;

typedef struct xge_ime_text_output_t xge_ime_text_output_t;
typedef int (*xge_ime_text_output_proc)(xge_ime_text_output_t* pOutput, void* pUser);

typedef struct xge_ime_candidate_info_t {
	uint32_t iSize;
	int bVisible;
	int bCanSelect;
	int iCount;
	int iSelection;
	int iPageStart;
	int iPageSize;
} xge_ime_candidate_info_t;

typedef struct xge_touch_point_t {
	uint64_t iId;
	float fX;
	float fY;
	float fDX;
	float fDY;
	int iPhase;
	int bChanged;
	int bDown;
} xge_touch_point_t;

typedef struct xge_touch_event_t {
	int iPhase;
	int iCount;
	xge_touch_point_t arrPoints[XGE_TOUCH_MAX];
} xge_touch_event_t;

typedef struct xge_gamepad_state_t {
	int bConnected;
	uint32_t iButtons;
	uint32_t iButtonsPressed;
	uint32_t iButtonsReleased;
	float arrAxes[XGE_GAMEPAD_AXIS_COUNT];
} xge_gamepad_state_t;

typedef int (*xge_scene_proc)(void* pUser);

/* Preinitialize; the window is created by Run. Copies the UTF-8 title. Other
 * descriptor pointers retain their explicit C lifetime contract. */
XGE_API int xgeInit(const xge_desc_t* pDesc);
/* Retain one independent code owner until successful Unit, including manual
 * mode with no callback. Failed initialization rolls it back. Hold/Drop obey
 * xge_callback_owner_t; the final Drop must cover the native return tail. */
XGE_API int xgeInitWithCode(const xge_desc_t* pDesc,const xge_callback_owner_t* codeOwner);
/* Compiled feature bits; compare with XGE_FEATURES in the consumer. */
XGE_API uint32_t xgeGetBuildFeatures(void);
/* Set size=sizeof(*out). A zero expected fingerprint checks features only. */
XGE_API int xgeGetBuildInfo(xge_build_info_t *out);
/* 校验调用方的 SDK 指纹与功能位是否兼容当前运行库。 */
XGE_API int xgeCheckBuildCompatibility(uint64_t fingerprint, uint32_t features);
/* 关闭引擎并释放全局资源（主循环结束后调用）。 */
XGE_API void xgeUnit(void);
/* Retires frame/quit/drag registrations and engine resources. Reports cleanup
 * failure independently of a diagnostic allocation, and rejects reentry. The
 * error callback remains available for shutdown logging until explicitly cleared.
 * Owned callbacks/owner admission in progress return INVALID_STATE for retry.
 * Native owned graphics resources return BUSY before any registrations or
 * engine state are changed. Release them (including user-installed retained
 * slots) and retry. An ended backend cannot restart with its old resources. */
XGE_API int xgeUnitChecked(void);
/* Native owned records, including creation in progress; not a GPU allocation
 * count. Raw caller-owned C records retain their explicit C lifetime contract. */
XGE_API uint64_t xgeGraphicsOwnedResourceCount(void);
/* 释放引擎 API 输出的堆块（如 xgeFontBuildXRFMemory 的产物）。 */
XGE_API void xgeMemoryFree(void* pData);
/* 创建窗口并进入主循环；每帧回调 onProc，直到退出。 */
XGE_API int xgeRun(xge_scene_proc procFrame, void* pUser);
/* Retained frame registration. Registration holds one real owner until
 * replacement, explicit clear or Unit. Replacement commits before old-owner
 * cleanup; that cleanup can fail while the new registration remains active.
 * Raw xgeRun remains caller-managed; no implicit owner is invented. */
XGE_API int xgeSetFrameCallbackOwned(xge_scene_proc procFrame, void* pUser, const xge_callback_owner_t* pOwner);
/* CPU-only publisher entry, independent of renderer/engine initialization.
 * 0 means continue; positive callback values mean a normal stop request.
 * A negative callback or ownership-cleanup failure is returned as status and
 * leaves pFrameResult unchanged. Retained snapshots cover the physical return
 * tail. Concurrent/recursive dispatch is rejected. During Run, only its
 * thread may dispatch. This function does not itself render or stop a loop. */
XGE_API int xgeFrameCallbackDispatchChecked(int* pFrameResult);
/* Manual/mobile Run retains registration after returning. Blocking Run
 * returns its first negative callback/cleanup status, retaining the first
 * diagnostic independently of later TLS changes (including a NULL first
 * diagnostic). Positive callback stop values are successful completion.
 * Quit is allowed in a callback; Unit rejects an active owned snapshot. */
XGE_API int xgeRunOwned(xge_scene_proc procFrame, void* pUser, const xge_callback_owner_t* pOwner);
/* Borrowed services must cover external COM return tails before publication. */
XGE_API int xgeRunOwnedWithTransfer(xge_scene_proc frame,void* user,
    const xge_callback_owner_t* owner,const xn_transfer_services_v1* services);
/* 立即退出主循环。 */
XGE_API void xgeQuit(void);
/* Native close and xgeRequestQuit call this on the UI thread. Return zero to
 * veto/defer (for example, while an asynchronous save confirmation is open).
 * xgeQuit remains unconditional and bypasses this callback. */
typedef int (*xge_quit_request_proc)(void* pUser);
/* 注册退出请求回调：返回 0 阻止退出，返回非 0 允许退出。xgeQuit 不经过此回调。 */
XGE_API void xgeSetQuitRequestCallback(xge_quit_request_proc proc, void* pUser);
/* Replace the quit-request handler, holding the optional owner for the
 * registration and separately for each dispatch. Clear with all NULLs. */
XGE_API int xgeSetQuitRequestCallbackOwned(xge_quit_request_proc proc, void* pUser,
	const xge_callback_owner_t* pOwner);
/* Evaluate a native close request without stopping the engine. Output is
 * written only on success; reentrant dispatch vetoes with a successful zero. */
XGE_API int xgeQuitRequestDispatch(int* pAllowed);
/* Request quit on an initialized engine. Call xgeQuit only if allowed.
 * A veto succeeds with *pAllowed = 0; failure leaves *pAllowed unchanged. */
XGE_API int xgeRequestQuitChecked(int* pAllowed);
/* 请求退出主循环（触发退出请求回调）。 */
XGE_API int xgeRequestQuit(void);
/* 请求渲染下一帧（on-demand 模式下唤醒帧循环）。 */
XGE_API void xgeRenderRequest(void);
/* Requests an on-demand frame after at most fDelaySeconds. Main-thread only. */
XGE_API void xgeRenderRequestAfter(float fDelaySeconds);
/* 手动模式：驱动一帧（处理事件+更新+绘制+呈现）。 */
XGE_API int xgeFrame(void);
/* 手动模式轮询运行状态：返回 1 运行中 / 0 已退出；未初始化或非手动模式返回错误。 */
XGE_API int xgeRender(void);
/* 清零帧统计。 */
XGE_API void xgeFrameStatsReset(void);
/* 输出帧统计（帧时间/绘制次数/批次数）。 */
XGE_API xge_frame_stats_t xgeFrameStatsGet(void);
#if XGE_HAS_DEBUGMODE
/* Debug APIs are only declared for xgedbg builds.
 * Build with -DXGE_DEBUGMODE=1 and link xgedbg instead of xge. */
XGE_API int xgeDebugGetStats(xge_debug_stats_t* pStats);
/* Writes a NUL-terminated capability report. Returns XGE_OK, or
 * XGE_ERROR_BUFFER_TOO_SMALL after writing a truncated NUL-terminated value. */
XGE_API int xgeDebugDumpCaps(char* sBuffer, int iSize);
#endif
/* 设置日志级别（TRACE..OFF）。 */
XGE_API int xgeLogSetLevel(int iLevel);
/* 读取日志级别。 */
XGE_API int xgeLogGetLevel(void);
/* 写一条日志（输出到 stderr）。 */
XGE_API int xgeLogWrite(int iLevel, const char* sTag, const char* sMessage);
/* 冲刷日志缓冲。 */
XGE_API int xgeLogFlush(void);
/* 注册错误回调（带重入保护）。 */
XGE_API int xgeSetErrorCallback(xge_error_proc onError, void* pUser);
/* Replace the error handler or clear it with all NULLs. Each report
 * holds its own owner snapshot. Failure dropping the previous owner does
 * not roll back the replacement. */
XGE_API int xgeSetErrorCallbackOwned(xge_error_proc onError, void* pUser,
	const xge_callback_owner_t* pOwner);
/* 主动上报一条错误（走错误回调链）。 */
XGE_API int xgeReportError(const xge_error_info_t* pError);
/* 取默认平台后端描述（Sokol）。 */
XGE_API xge_platform_backend_t xgePlatformBackendDefault(void);
/* 注入平台后端描述。 */
XGE_API int xgePlatformBackendSet(const xge_platform_backend_t* pBackend);
/* 取当前平台后端描述。 */
XGE_API xge_platform_backend_t xgePlatformBackendGet(void);
/* 取默认图形后端（GLCore/GLES3/WebGL2 按平台）。 */
XGE_API xge_graphics_backend_t xgeGraphicsBackendDefault(void);
/* 注入图形后端描述。 */
XGE_API int xgeGraphicsBackendSet(const xge_graphics_backend_t* pBackend);
/* 取当前图形后端描述。 */
XGE_API xge_graphics_backend_t xgeGraphicsBackendGet(void);
/* Default names are static. Current names borrow the current descriptor on
 * the engine creator thread. With no initialized engine, return defaults. */
XGE_API int xgePlatformBackendDefaultInfo(xge_backend_info_t* output);
/* Write the built-in graphics backend type, static name and callback mask.
 * Does not require or initialize an engine. */
XGE_API int xgeGraphicsBackendDefaultInfo(xge_backend_info_t* output);
/* Read the current platform backend type and callback mask on the engine
 * creator thread, borrowing its name. Before engine init, return defaults. */
XGE_API int xgePlatformBackendCurrentInfo(xge_backend_info_t* output);
/* Read the current graphics backend type and callback mask on the engine
 * creator thread, borrowing its name. Before engine init, return defaults. */
XGE_API int xgeGraphicsBackendCurrentInfo(xge_backend_info_t* output);
/* 输出 GPU 能力（后端/版本/上限）。 */
XGE_API int xgeGpuCapsGet(xge_gpu_caps_t* pCaps);
/* 输出平台能力（窗口/剪贴板/IME/手柄等位）。 */
XGE_API int xgePlatformCapsGet(xge_platform_caps_t* pCaps);
/* 输出平台运行时信息（后端/目标/驱动版本）。 */
XGE_API int xgePlatformRuntimeGet(xge_platform_runtime_t* pRuntime);
/* Borrowed backend-native handle for the primary XGE window. The concrete
 * type is platform-specific; callers own all casts and native operations. */
XGE_API void* xgePlatformNativeHandle(void);
typedef int (*xge_native_window_proc)(void* window,void* user);
/* Creator-thread synchronous visit. The borrowed window handle is valid for
 * the callback only. A missing window returns OK and visited=false. A
 * failure leaves visited untouched. */
XGE_API int xgePlatformVisitNativeHandle(xge_native_window_proc visit,void* user,bool* visited);
/* 输出拖放能力位（拖出/多格式等，多能力仅 Windows）。 */
XGE_API int xgeDragDropCapsGet(xge_drag_drop_caps_t* pCaps);
/* 创建多格式数据对象（拖放/剪贴板载荷）。 */
XGE_API int xgeDataObjectCreate(xge_data_object* ppData);
/* 数据对象引用计数加一。 */
XGE_API int xgeDataObjectAddRef(xge_data_object pData);
/* 数据对象引用计数减一，归零时释放。 */
XGE_API void xgeDataObjectRelease(xge_data_object pData);
/* 以立即值写入指定格式数据（内部复制）。 */
XGE_API int xgeDataObjectSet(xge_data_object pData, const char* sFormat,
	const void* pValue, size_t iSize);
/* 以惰性回调提供指定格式数据（用到才读取）。 */
XGE_API int xgeDataObjectSetProvider(xge_data_object pData,
	const char* sFormat, xge_data_provider_proc onRead,
	xge_data_provider_free_proc onFree, void* pUser);
/* Owned origin is sticky. Raw providers cannot enter an Owned object.
 * References are real native RC. Semantic calls/cleanup are creator-affine.
 * Capture owner Drop is checked and consumes one acquired reference on every
 * result, including false with no diagnostic. No second cleanup closure. */
XGE_API int xgeDataObjectCreateOwned(xge_data_object* pOutput);
/* Acquire another reference to the same Owned object on its creator
 * thread. Raw objects are rejected; failure clears *pOutput. */
XGE_API int xgeDataObjectShareOwned(xge_data_object source,xge_data_object* pOutput);
/* Test whether data was created as Owned, regardless of its current
 * formats. NULL and raw objects return false. */
XGE_API bool xgeDataObjectIsOwned(xge_data_object data);
/* Release one Owned reference. Check *pConsumed even on failure: final
 * cleanup can consume the reference despite a provider Drop error. */
XGE_API int xgeDataObjectReleaseOwnerChecked(xge_data_object data,bool* pConsumed);
/* Release one Owned reference. An error need not mean it is still held;
 * use xgeDataObjectReleaseOwnerChecked instead if retries are needed. */
XGE_API int xgeDataObjectReleaseChecked(xge_data_object data);
/* Install a lazy reader for a nonempty format on an Owned object. A
 * valid owner is required and held separately for each read. Return zero
 * from proc on success. Old provider cleanup failure does not undo the swap. */
XGE_API int xgeDataObjectSetProviderOwned(xge_data_object data,const char* sFormat,
    xge_data_provider_owned_proc proc,void* pUser,const xge_callback_owner_t* pOwner);
/* Replace the provider's required size and copy from data only if the
 * whole value fits. Size queries and short buffers return XGE_OK here;
 * the enclosing read reports any final capacity shortfall. */
XGE_API int xgeDataOutputSet(xge_data_output_t* output,const void* data,size_t size);
/* Extend the required byte count to max(iRequired, offset + size).
 * A fitting write zero-fills any gap. A short buffer skips this write
 * without error or rollback; offset overflow is invalid. */
XGE_API int xgeDataOutputWrite(xge_data_output_t* output,size_t offset,const void* data,size_t size);
/* Borrow the object's XRT reference without retaining it. Its trace
 * visits the current payload generations. NULL and raw objects yield zero. */
XGE_API xrtownershipref xgeDataObjectOwnership(xge_data_object data);
/* Get the static XRT hold/drop and collection adapter for an Owned
 * object or payload generation, or NULL for a foreign reference. */
XGE_API const xrtownershipadapterv1* xgeDataObjectOwnershipAdapterV1(xrtownershipref ref);
/* Get the static readiness and claim-preparation hooks for the data
 * object and generation family, or NULL for a foreign reference. */
XGE_API const xrtownershippreparationv1* xgeDataObjectOwnershipPreparationV1(xrtownershipref ref);
/* Get the static collection busy probe for a data object or generation,
 * or NULL for a foreign reference. Active reads prevent collection. */
XGE_API const xrtownershipquiescencev1* xgeDataObjectOwnershipQuiescenceV1(xrtownershipref ref);
/* Get the static finish and checked-drop hooks for a data object or
 * generation, or NULL for a foreign reference. Finishing an owned provider
 * generation drops its owner. */
XGE_API const xrtownershipfinishv2* xgeDataObjectOwnershipCompletionV2(xrtownershipref ref);
/* Get the static finalization hooks for a data object or generation,
 * or NULL for a foreign reference. Check completion separately from status. */
XGE_API const xrtownershipfinalizationv1* xgeDataObjectOwnershipFinalizationV1(xrtownershipref ref);
/* Test for a data object or generation reference not yet in finalization
 * or later cleanup. This does not check the creator thread or retain data. */
XGE_API bool xgeDataObjectOwnershipReadReady(xrtownershipref ref);

/* 读取格式数量。 */
XGE_API int xgeDataObjectFormatCount(xge_data_object pData);
/* 按索引取格式名。 */
XGE_API const char* xgeDataObjectFormatAt(xge_data_object pData, int iIndex);
/* 是否包含指定格式。 */
XGE_API int xgeDataObjectHas(xge_data_object pData, const char* sFormat);
/* NULL/0 queries the required byte count without copying. Immediate values
 * do not write a short output. A lazy provider may have completed earlier
 * Write commands before a later command makes the whole read too small;
 * explicit caller buffers keep those bytes. Required size is still returned. */
XGE_API int xgeDataObjectGet(xge_data_object pData, const char* sFormat,
	void* pOutput, size_t iCapacity, size_t* pOutputSize);
/* 注册拖放事件回调（进入/悬停/放下/离开）。 */
XGE_API int xgeDragEventCallbackSet(xge_drag_event_proc onEvent, void* pUser);
/* Replace either drag handler with one returning a single allowed effect
 * or NONE. Each dispatch holds its own owner snapshot. Clear with all NULLs. */
XGE_API int xgeDragEventCallbackSetOwned(xge_drag_event_proc onEvent, void* pUser,
	const xge_callback_owner_t* pOwner);
/* Replace either drag handler with one returning status separately from
 * the effect. Dispatch publishes the effect only after successful cleanup. */
XGE_API int xgeDragEventCallbackSetCheckedOwned(xge_drag_event_checked_proc onEvent,
    void* pUser,const xge_callback_owner_t* pOwner);
/* Status and negotiated effect are independent; output is unchanged on
 * invalid input or owner Hold/Drop failure. */
XGE_API int xgeDragEventDispatchChecked(const xge_drag_event_t* pEvent, uint32_t* pEffect);
/* Dispatches a platform drag event synchronously. Custom window backends use
 * this entry point so effect negotiation completes before returning to the OS. */
XGE_API uint32_t xgeDragEventDispatch(const xge_drag_event_t* pEvent);
/* 发起拖出会话（完整 OLE 拖出仅 Windows；其他平台仅内部会话）。 */
XGE_API int xgeDragBegin(xge_data_object pData, uint32_t iAllowedEffects,
	uint32_t iSuggestedEffect);
/* Start a drag with an Owned data object and valid V1 transfer services.
 * The session retains data. Suggest zero or one allowed effect; Windows
 * wraps the native data object and drop source before DoDragDrop. */
XGE_API int xgeDragBeginWithTransfer(xge_data_object data,uint32_t allowedEffects,
    uint32_t suggestedEffect,const xn_transfer_services_v1* services);
/* 取消当前拖放会话。 */
XGE_API int xgeDragCancel(void);
/* 是否有拖放会话进行中。 */
XGE_API int xgeDragIsActive(void);
/* Writes a NUL-terminated string. Returns XGE_OK, or XGE_ERROR_BUFFER_TOO_SMALL
 * after writing a truncated NUL-terminated value. */
XGE_API int xgeGraphicsShaderHeaderGet(int iBackend, char* sBuffer, int iSize);
/* 输出指定后端的 GL 库候选名（按优先序）。 */
XGE_API int xgeGraphicsLibraryNameGet(int iBackend, int iIndex, char* sBuffer, int iSize);
/* 输出后端的能力映射表（纹理格式/功能位）。 */
XGE_API int xgeGraphicsMappingGet(int iBackend, xge_graphics_mapping_t* pMapping);
/* 直接切换当前场景（不压栈）。 */
XGE_API int xgeSceneSet(xge_scene pScene);
/* Checked clear may make partial progress. A failed Leave preserves its
 * entry; onFree consumes the removed entry even on failure and may free it.
 * A scene occupies at most one stack slot. Setting the sole current scene
 * or replacing the current scene with itself is an idempotent no-op. */
XGE_API int xgeSceneClear(void);
/* 压栈并切换场景（可 xgeScenePop 返回）。 */
XGE_API int xgeScenePush(xge_scene pScene);
/* 弹出栈顶场景并恢复上一场景。 */
XGE_API int xgeScenePop(void);
/* 以新场景替换栈顶。 */
XGE_API int xgeSceneReplace(xge_scene pScene);
/* 取当前场景；无场景返回 NULL。 */
XGE_API xge_scene xgeSceneCurrent(void);
/* 读取场景栈深度。 */
XGE_API int xgeSceneCount(void);
/* 向当前场景分发输入事件。 */
XGE_API int xgeSceneDispatchEvent(const xge_event_t* pEvent);
/* 设置更新策略（可变步长或定步长 fFixedSeconds，iMaxUpdates 防螺旋）。 */
XGE_API int xgeSceneUpdateStrategySet(int iMode, float fFixedStep, int iMaxUpdates);
/* 读取当前更新策略参数。 */
XGE_API void xgeSceneUpdateStrategyGet(int* pMode, float* pFixedStep, int* pMaxUpdates);

/* Creator-thread configuration and stack operations. Create clears output on
 * failure and does not require an initialized renderer. Removal calls onFree
 * once per completed activation, independently of final object destruction.
 * Release consumes iff *consumed, even when cleanup reports a failure. */
XGE_API int xgeSceneCreateOwned(xge_scene_owned* output);
/* The independent owner protects native policy/engine code even with no
 * callbacks. Its hooks must be resident or otherwise cover their own native
 * return tails. NULL keeps the explicit C-host code-residency contract. */
XGE_API int xgeSceneCreateOwnedWithCode(xge_scene_owned* output,const xge_callback_owner_t* codeOwner);
/* Acquire another reference to the same scene on its creator thread.
 * On failure, *output is cleared. */
XGE_API int xgeSceneShareOwned(xge_scene_owned scene,xge_scene_owned* output);
/* Release one reference. Check *consumed even on error: final cleanup
 * requires the creator thread and a failed owner Drop can consume the ref. */
XGE_API int xgeSceneReleaseOwnerChecked(xge_scene_owned scene,bool* consumed);
/* Release one reference. Cleanup can fail after consumption; use
 * xgeSceneReleaseOwnerChecked instead if retries are needed. */
XGE_API int xgeSceneReleaseChecked(xge_scene_owned scene);
/* Set scene as the sole entry, retaining a stack reference. Setting the
 * sole entry again is a no-op. NULL clears the stack. A failed Enter does
 * not restore the previous stack. */
XGE_API int xgeSceneSetOwned(xge_scene_owned scene);
/* Pause the top and enter a scene not already on the stack. If Enter
 * fails, drop the stack's new reference and attempt to resume the old top. */
XGE_API int xgeScenePushOwned(xge_scene_owned scene);
/* Replace the top, pushing on an empty stack. Replacing the top with
 * itself is a no-op. A failed Enter does not restore the removed scene. */
XGE_API int xgeSceneReplaceOwned(xge_scene_owned scene);
/* Empty stack succeeds with NULL; a caller-owned raw top is UNSUPPORTED. */
XGE_API int xgeSceneCurrentOwned(xge_scene_owned* output);
/* Read the entered flag, which remains set while paused and after a
 * failed Leave. Write *output only on success. */
XGE_API int xgeSceneEnteredGet(xge_scene_owned scene,bool* output);
/* Read the paused flag on the creator thread. A failed Resume leaves it
 * set; a failed query leaves *output unchanged. */
XGE_API int xgeScenePausedGet(xge_scene_owned scene,bool* output);
/* Set the callback run before the entered flag is set. Failure removes
 * the new entry without calling Leave or Free. For all scene slots, clear
 * with NULL callback/user/owner. Each call holds its own owner snapshot. */
XGE_API int xgeSceneEnterCallbackSetOwned(xge_scene_owned scene,xge_scene_proc callback,void* user,const xge_callback_owner_t* owner);
/* Set the callback run before removal. A failed Leave keeps the scene
 * on the stack and skips Free. */
XGE_API int xgeSceneLeaveCallbackSetOwned(xge_scene_owned scene,xge_scene_proc callback,void* user,const xge_callback_owner_t* owner);
/* Set the callback run before a push covers this scene. Failure aborts
 * the push without setting the paused flag. */
XGE_API int xgeScenePauseCallbackSetOwned(xge_scene_owned scene,xge_scene_proc callback,void* user,const xge_callback_owner_t* owner);
/* Set the callback run when a paused scene is uncovered. Failure does
 * not undo a completed pop. */
XGE_API int xgeSceneResumeCallbackSetOwned(xge_scene_owned scene,xge_scene_proc callback,void* user,const xge_callback_owner_t* owner);
/* Set the draw callback run after updates when this scene is on top.
 * As with other slots, an old owner Drop error does not undo the swap. */
XGE_API int xgeSceneDrawCallbackSetOwned(xge_scene_owned scene,xge_scene_proc callback,void* user,const xge_callback_owner_t* owner);
/* Set the callback run after stack removal, not at final reference
 * release. Failure does not put the scene back on the stack. */
XGE_API int xgeSceneFreeCallbackSetOwned(xge_scene_owned scene,xge_scene_proc callback,void* user,const xge_callback_owner_t* owner);
/* Set the top scene's synchronous input handler. The event is borrowed
 * for the call; return XGE_OK on success, not a handled flag. */
XGE_API int xgeSceneEventCallbackSetOwned(xge_scene_owned scene,xge_scene_owned_event_proc callback,void* user,const xge_callback_owner_t* owner);
/* Set the update callback receiving the frame or fixed step in seconds.
 * Changing a top-scene callback during update stops further steps and draw. */
XGE_API int xgeSceneUpdateCallbackSetOwned(xge_scene_owned scene,xge_scene_owned_update_proc callback,void* user,const xge_callback_owner_t* owner);
/* Borrow the scene's XRT reference without retaining it. Its trace
 * visits the code owner and registered callback owners. NULL yields zero. */
XGE_API xrtownershipref xgeSceneOwnership(xge_scene_owned scene);
/* Get the static scene hold/drop and collection adapter, or NULL for a
 * reference outside this family. */
XGE_API const xrtownershipadapterv1* xgeSceneOwnershipAdapterV1(xrtownershipref ref);
/* Get the static scene readiness and claim-preparation hooks, or NULL
 * for a non-scene reference. */
XGE_API const xrtownershippreparationv1* xgeSceneOwnershipPreparationV1(xrtownershipref ref);
/* Get the static scene busy probe for collection, or NULL for a non-scene
 * reference. Active callback invocations keep the scene busy. */
XGE_API const xrtownershipquiescencev1* xgeSceneOwnershipQuiescenceV1(xrtownershipref ref);
/* Get the static scene finish and checked-drop hooks, or NULL for a
 * non-scene reference. Finish releases the code owner. */
XGE_API const xrtownershipfinishv2* xgeSceneOwnershipCompletionV2(xrtownershipref ref);
/* Get the static scene finalization hooks, or NULL for a non-scene
 * reference. Completion is separate from callback-owner cleanup status. */
XGE_API const xrtownershipfinalizationv1* xgeSceneOwnershipFinalizationV1(xrtownershipref ref);
/* Test for a scene reference not yet in finalization or later cleanup.
 * This does not check the creator thread or grant scene access. */
XGE_API bool xgeSceneOwnershipReadReady(xrtownershipref ref);

/* 读取窗口客户区宽度（像素）。 */
XGE_API int xgeGetWidth(void);
/* 读取窗口客户区高度（像素）。 */
XGE_API int xgeGetHeight(void);
/* 设置系统光标形状。 */
XGE_API int xgeSetCursor(int iCursor);
/* 读取当前光标形状。 */
XGE_API int xgeGetCursor(void);
/* 读取上一帧到当前帧的时间（秒）。 */
XGE_API float xgeGetDelta(void);
/* 读取当前帧率。 */
XGE_API int xgeGetFPS(void);
/* 高精度计时器当前值（秒）。 */
XGE_API double xgeTimer(void);
/* 读取墙钟时间（秒）。 */
XGE_API int64_t xgeTimeNow(void);
/* 阻塞休眠指定秒数。 */
XGE_API void xgeSleep(uint32_t iMilliseconds);
/* 设置窗口标题。 */
XGE_API void xgeSetTitle(const char* sTitle);
/* Creator-thread only. Copy first, then publish; OOM preserves the old title.
 * Valid after Init and during Run. Before Run it updates the future window. */
XGE_API int xgeSetTitleChecked(const char* sTitle);
/* Creator-thread borrowed snapshot, valid until successful SetTitle or Unit;
 * NULL when unavailable. Language bindings must copy it during the call. */
XGE_API const char* xgeGetTitle(void);

/* 手动帧开始：进入帧上下文（配合 xgeEnd 使用）。 */
XGE_API int xgeBegin(void);
/* 手动帧结束：冲刷绘制并呈现。 */
XGE_API int xgeEnd(void);
/* 立即冲刷新全部绘制命令与自动批。 */
XGE_API int xgeFlush(void);
/* 查询渲染线程能力；当前恒报 bSupported=0（预留）。 */
XGE_API int xgeRenderThreadCapsGet(xge_render_thread_caps_t* pCaps);
/* 渲染线程 EGL 上下文设置；当前恒返回 XGE_ERROR_UNSUPPORTED（预留接口）。 */
XGE_API int xgeRenderThreadEGLSet(const xge_egl_desc_t* pDesc);
/* 关闭渲染线程真实生效；开启恒返回 XGE_ERROR_UNSUPPORTED（无后端提供持久共享上下文）。 */
XGE_API int xgeRenderThreadSet(int bEnabled);
/* 读取渲染线程开关状态（当前实现下开启恒失败，故恒为关闭）。 */
XGE_API int xgeRenderThreadGet(void);
/* 以颜色清屏（RGBA8）。 */
XGE_API void xgeClear(uint32_t iColor);
/* 呈现当前帧到屏幕（手动模式）。 */
XGE_API void xgePresent(void);
/* 登记脏矩形并请求按需渲染；当前仅记录统计，不驱动局部重绘。 */
XGE_API void xgeInvalidateRect(xge_rect_t tRect);
#if XGE_HAS_DEBUGMODE
/* Dirty rect inspection is a debug feature; xge keeps only the runtime
 * invalidation mechanism. Build with -DXGE_DEBUGMODE=1 and link xgedbg. */
XGE_API int xgedbgDirtyRectCount(void);
/* 读取调试脏矩形记录（仅 XGE_DEBUGMODE 编译）。 */
XGE_API int xgedbgDirtyRectGet(int iIndex, xge_rect_t* pRect);
/* 清空调试脏矩形记录（仅 XGE_DEBUGMODE 编译）。 */
XGE_API void xgedbgDirtyRectClear(void);
#endif
/* 按 r/g/b/a 分量合成颜色值。 */
XGE_API uint32_t xgeColorRGBA(int iR, int iG, int iB, int iA);
/* 把颜色值分解为 r/g/b/a 分量。 */
XGE_API xge_color_t xgeColorUnpack(uint32_t iColor);
/* 设置全局混合模式（NONE/ALPHA/ADD/MULTIPLY/SCREEN/DARKEN/LIGHTEN）：
 * 注意：OVERLAY..LUMINOSITY 等高级模式当前仅告警并忽略，高级合成仅在 ShapeEx 内可用。 */
XGE_API void xgeBlendSet(int iBlend);
/* 读取全局混合模式。 */
XGE_API int xgeBlendGet(void);
/* 开关深度测试。 */
XGE_API void xgeDepthTestSet(int bEnabled);
/* 读取深度测试开关。 */
XGE_API int xgeDepthTestGet(void);
/* 重置为默认 2D 正交相机（Y 轴向下，原点左上）。 */
#if XGE_ENABLE_2D
XGE_API xge_camera_t xgeCameraDefault(float fWidth, float fHeight);
/* 设置透视相机（2.5D 顶点经 CPU 投影后绘制）。 */
XGE_API xge_camera_t xgeCameraPerspective(float fWidth, float fHeight, float fFovY, float fNearZ, float fFarZ);
/* 设置相机（正交或透视）。 */
XGE_API void xgeCameraSet(const xge_camera_t* pCamera);
/* 读取当前相机参数。 */
XGE_API xge_camera_t xgeCameraGet(void);
/* 世界坐标转屏幕坐标（按当前相机）。 */
XGE_API xge_vec2_t xgeWorldToScreen(xge_vec2_t tPoint);
/* 屏幕坐标转世界坐标（按当前相机）。 */
XGE_API xge_vec2_t xgeScreenToWorld(xge_vec2_t tPoint);
#endif
/* 注册资源 scheme provider（最多 8 个，自定义 URI 解析）。 */
XGE_API int xgeResourceProviderAdd(const xge_resource_provider_t* pProvider);
/* Global external roots. Registration copies the scheme/root and holds the
 * callback owner; each load holds a snapshot through its complete return.
 * Clear may run inside the callback. Results own their copied bytes and do not
 * retain the callback. Callbacks run on the loading caller, never an implicit
 * worker. Metadata publication/clear is synchronized; callers synchronize
 * mutable callback state and individual resource records. */
XGE_API int xgeResourceProviderAddOwned(const char* sScheme,
    xge_resource_read_owned_proc proc,void* pUser,const xge_callback_owner_t* pOwner);
/* read receives a normalized pack path under root; rejects '..' segments.
 * Capture the pack in the callback owner; no borrowed pack userdata is needed. */
XGE_API int xgeResourceXPackProviderAddOwned(const char* sRoot,
    xge_resource_read_owned_proc proc,void* pUser,const xge_callback_owner_t* pOwner);
/* Replace the provider callback's output with a copy of iSize bytes (at most
 * INT32_MAX). Zero clears it; NULL data is allowed only for zero bytes.
 * Invalid input or allocation failure leaves the previous bytes intact and
 * latches the error for subsequent sets and for an otherwise successful read. */
XGE_API int xgeResourceOutputSet(xge_resource_output_t* pOutput,const void* pData,size_t iSize);
/* 移除全部自定义 provider。 */
XGE_API void xgeResourceProviderClear(void);
/* Detaches every registration before dropping any owner. Drop failures consume
 * their acquired references and are reported once; clear must not be retried
 * on those references. Unit also clears pre-init registrations. */
XGE_API int xgeResourceProviderClearChecked(void);
/* 注册 xpack 打包资源 provider（res:// 打包路径）。 */
XGE_API int xgeResourceXPackProviderAdd(const xge_xpack_provider_t* pProvider);
/* 按 URI 加载资源（依次查询 provider 链）。 */
XGE_API int xgeResourceLoad(const char* sURI, xge_resource_t* pResource);
/* Copies the exact memory span. NULL is valid only with a zero size. */
XGE_API int xgeResourceLoadMemory(const void* pData, int iSize, xge_resource_t* pResource);
/* 释放资源对象。 */
XGE_API void xgeResourceFree(xge_resource_t* pResource);
/* 解压 zstd 数据块（引擎内建解压器）。 */
XGE_API int xgeZstdDecompress(void* pOutput, int iOutputCapacity, const void* pInput, int iInputSize, int* pOutputSize);
/* 初始化微信小程序后端（切 WebGL2，由宿主 JS 驱动帧）。 */
XGE_API int xgeMiniProgramInit(const xge_miniprogram_desc_t* pDesc);
/* 以画布尺寸与 DPR 简化初始化小程序后端。 */
XGE_API int xgeMiniProgramInitSimple(int iWidth, int iHeight, float fDevicePixelRatio);
/* 释放小程序后端。 */
XGE_API void xgeMiniProgramUnit(void);
/* Clear the bridge, its res:// provider and frame timing. Concurrent
 * configuration returns XGE_ERROR_BUSY. Cleanup errors after removal do
 * not restore the bridge. */
XGE_API int xgeMiniProgramUnitChecked(void);
/* 注册宿主 JS 桥回调（request_frame/load_resource/audio 等）。 */
XGE_API int xgeMiniProgramSetBridge(const xge_miniprogram_bridge_t* pBridge);
/* Install the callback group and replace its res:// provider together.
 * An empty descriptor with no owner clears the bridge. If retiring the
 * previous owner fails, the new bridge stays installed. */
XGE_API int xgeMiniProgramSetBridgeOwned(const xge_miniprogram_owned_bridge_t* pBridge,
	const xge_callback_owner_t* pOwner);
/* fTimeSeconds is a finite, monotonic host timestamp in seconds. */
XGE_API int xgeMiniProgramFrame(double fTimeSeconds);
/* 通知画布尺寸/像素比变更。 */
XGE_API int xgeMiniProgramResize(int iWidth, int iHeight, float fDevicePixelRatio);
/* Synchronously consumes iCount touch records. A zero count permits NULL.
 * An invalid phase is rejected before modifying touch state. */
XGE_API int xgeMiniProgramTouch(int iPhase, const xge_miniprogram_touch_t* pTouches, int iCount);
/* 注入单个触摸点事件。 */
XGE_API int xgeMiniProgramTouchOne(int iPhase, int iId, float fX, float fY, float fForce);
/* 注入文本输入码点。 */
XGE_API int xgeMiniProgramText(uint32_t iCodepoint);
/* 请求宿主调度下一帧。 */
XGE_API int xgeMiniProgramRequestFrame(void);
/* 音频指令转发（实际播放由宿主 JS 侧执行）。pData is borrowed for this call. */
XGE_API int xgeMiniProgramAudioCommand(int iCommand, int iHandle, const void* pData, int iSize);
/* 输出 EGL 能力信息。 */
XGE_API int xgeEGLCapsGet(xge_egl_caps_t* pCaps);
/* Raw caller-owned EGL context (PBuffer/Surfaceless/native surface), enabled
 * by XGE_ENABLE_EGL. This alone does not attach the XGE renderer or manage
 * engine/GPU resource lifetimes; safe owning sessions use a separate contract. */
XGE_API int xgeEGLInit(xge_egl_context_t* pContext, const xge_egl_desc_t* pDesc);
/* 释放 EGL 上下文。 */
XGE_API void xgeEGLUnit(xge_egl_context_t* pContext);
/* Checked, retryable reverse-order cleanup. Successfully released handles are
 * cleared individually; failures preserve the remaining cleanup obligation.
 * The legacy void entry also preserves the record on failure. */
XGE_API int xgeEGLUnitChecked(xge_egl_context_t* pContext);
/* 绑定 EGL 上下文到当前线程。 */
XGE_API int xgeEGLMakeCurrent(xge_egl_context_t* pContext);
/* Requires an initialized manual engine, no other active graphics context and
 * no current foreign EGL context. Disabled SDKs return UNSUPPORTED.
 * On failure, a non-NULL output retains a checked cleanup obligation. */
XGE_API int xgeGraphicsContextCreateEglOwned(xge_graphics_context* out,int width,int height,bool surfaceless,
    const xge_callback_owner_t* codeOwner);
/* Use a hidden WGL OpenGL 3.3 drawable on Windows, or an EGL GLES3 PBuffer
 * in an EGL-enabled SDK. Requires the same exclusive manual engine lifetime
 * and observes the same failed-creation cleanup contract as the EGL factory. */
XGE_API int xgeGraphicsContextCreateOffscreenOwned(xge_graphics_context* out,int width,int height,
    const xge_callback_owner_t* codeOwner);
/* On the creator thread, share an attached, non-closing context without
 * creating another native context. Clears out on failure. */
XGE_API int xgeGraphicsContextShareOwned(xge_graphics_context context,xge_graphics_context* out);
/* Last release logically retires the renderer, cancelling its private queues.
 * Existing children remain usable with the retained context; new graphics
 * owners are refused. Storage/code remain until all children have released and
 * checked native cleanup completes. DEFERRED consumes none. A completed graphics
 * epoch requires engine Unit/Init before another context, as with Sokol Run.
 * An active callback/pass or a wrong thread cannot physically destroy it. */
XGE_API int xgeGraphicsContextReleaseOwnerChecked(xge_graphics_context context,bool* consumed);
/* Release a context without reporting consumption separately. Use
 * xgeGraphicsContextReleaseOwnerChecked when deciding whether to retry. */
XGE_API int xgeGraphicsContextReleaseChecked(xge_graphics_context context);
/* On the creator thread, query an attached, non-closing context. Set out->size
 * to sizeof(*out) first. Reports native currentness and the number of other
 * graphics resource owners. Does not bind the context. */
XGE_API int xgeGraphicsContextInfoGet(xge_graphics_context context,xge_graphics_context_info_t* out);
/* Bind the attached native context on its creator thread. XGE marks graphics
 * ready only if the bind succeeds and the native context is current. */
XGE_API int xgeGraphicsContextMakeCurrent(xge_graphics_context context);
/* Borrow the context's ownership-graph identity without retaining it. NULL
 * context yields an empty reference. */
XGE_API xrtownershipref xgeGraphicsContextOwnership(xge_graphics_context context);
/* Get the graphics context's static XRT hold/drop and collection adapter, or
 * NULL for a reference outside this family. */
XGE_API const xrtownershipadapterv1* xgeGraphicsContextOwnershipAdapterV1(xrtownershipref ref);
/* Get the static graphics context readiness and claim-preparation hooks, or
 * NULL for a reference outside this family. */
XGE_API const xrtownershippreparationv1* xgeGraphicsContextOwnershipPreparationV1(xrtownershipref ref);
/* Get the static graphics context busy-state probe for collection, or NULL for
 * a reference outside this family. */
XGE_API const xrtownershipquiescencev1* xgeGraphicsContextOwnershipQuiescenceV1(xrtownershipref ref);
/* Get the static graphics context finish and checked-drop hooks, or NULL for
 * a reference outside this family. */
XGE_API const xrtownershipfinishv2* xgeGraphicsContextOwnershipCompletionV2(xrtownershipref ref);
/* Get the static graphics context finalization hooks with an explicit
 * completion flag, or NULL for a reference outside this family. */
XGE_API const xrtownershipfinalizationv1* xgeGraphicsContextOwnershipFinalizationV1(xrtownershipref ref);
/* Test whether ref belongs to a graphics context that is not finalizing,
 * finalized, cleared, finishing or finished. Does not check whether the
 * context is attached or current, or whether the thread may use it. */
XGE_API bool xgeGraphicsContextOwnershipReadReady(xrtownershipref ref);
/* A manual renderer over immutable backend snapshots. init/begin/end return
 * OK or a negative error; poll preserves all nonnegative native results.
 * hooks owns the native context even after partial init. On failed creation a
 * non-NULL output retains a checked cleanup duty. Hooks and backend owners must
 * keep their complete callback return tails valid, including reentrant release. */
XGE_API int xgeHostSessionCreateOwned(xge_host_session* out,const xge_host_session_desc_t* desc,
    xge_platform_backend_ref platform,xge_graphics_backend_ref graphics,
    const xge_host_context_hooks_t* hooks,const xge_callback_owner_t* hooksOwner);
/* On the creator thread, acquire another owned reference to the same attached,
 * non-closing host session. Clears out on failure. */
XGE_API int xgeHostSessionShareOwned(xge_host_session host,xge_host_session* out);
/* Open frames/passes/callbacks defer without consuming. Last release otherwise
 * retires the renderer; retained GPU children delay physical context cleanup.
 * Successful individual cleanup steps are never repeated. */
XGE_API int xgeHostSessionReleaseOwnerChecked(xge_host_session host,bool* consumed);
/* Release a host session without reporting consumption separately. Use
 * xgeHostSessionReleaseOwnerChecked when deciding whether to retry. */
XGE_API int xgeHostSessionReleaseChecked(xge_host_session host);
/* Read applied dimensions and cached graphics/frame/lifecycle state on the
 * creator thread, without calling the host hooks. Set out->size to
 * sizeof(*out) first. Queued resize dimensions are not reported yet. */
XGE_API int xgeHostSessionInfoGet(xge_host_session host,xge_host_session_info_t* out);
/* Query the native current-context hook on the creator thread without binding
 * the context. Updates XGE's cached graphics-ready state. */
XGE_API int xgeHostSessionIsCurrent(xge_host_session host,bool* current);
/* On the creator thread, bind through the host hook if not already current,
 * then verify currentness before marking XGE graphics ready. */
XGE_API int xgeHostSessionMakeCurrent(xge_host_session host);
/* CPU-only queued resize; safe inside poll. Applied/validated by next begin. */
XGE_API int xgeHostSessionResize(xge_host_session host,int width,int height,float dpiScale,uint32_t framebuffer);
/* Poll platform events on the creator thread while idle. Return the poll
 * callback's nonnegative result unchanged, zero with no poll callback, or a
 * negative error. The callback may queue a resize. */
XGE_API int xgeHostSessionPoll(xge_host_session host);
/* Begin an explicit frame on the creator thread while idle. Ensure the
 * context is current, validate any queued resize and bind the framebuffer.
 * A failed begin balances any accepted backend begin without leaving a frame
 * open. Does not dispatch registered frame or scene callbacks. */
XGE_API int xgeHostSessionBegin(xge_host_session host);
/* End the open frame on the creator thread; all passes must be closed first.
 * Once end runs, the frame is closed even on callback failure. Only success
 * leaves a pending presentation. */
XGE_API int xgeHostSessionEnd(xge_host_session host);
/* On the creator thread, make the context current if needed and consume the
 * pending frame through the optional platform present callback. Once consumed,
 * per-frame input resets even if the callback reports an error. */
XGE_API int xgeHostSessionPresent(xge_host_session host);
/* On the creator thread, consume a pending presentation without calling the
 * platform present callback. Reset per-frame input and return to idle. */
XGE_API int xgeHostSessionDiscardFrame(xge_host_session host);
/* Borrow the host session's ownership-graph identity without retaining it.
 * The graph traces retained backends and the hooks owner. NULL yields an
 * empty reference. */
XGE_API xrtownershipref xgeHostSessionOwnership(xge_host_session host);
/* Get the host session's static XRT hold/drop and collection adapter, or NULL
 * for a reference outside this family. */
XGE_API const xrtownershipadapterv1* xgeHostSessionOwnershipAdapterV1(xrtownershipref ref);
/* Get the static host session readiness and claim-preparation hooks, or NULL
 * for a reference outside this family. */
XGE_API const xrtownershippreparationv1* xgeHostSessionOwnershipPreparationV1(xrtownershipref ref);
/* Get the static host session busy-state probe for collection, or NULL for a
 * reference outside this family. */
XGE_API const xrtownershipquiescencev1* xgeHostSessionOwnershipQuiescenceV1(xrtownershipref ref);
/* Get the static host session finish and checked-drop hooks, or NULL for a
 * reference outside this family. */
XGE_API const xrtownershipfinishv2* xgeHostSessionOwnershipCompletionV2(xrtownershipref ref);
/* Get the static host session finalization hooks with an explicit completion
 * flag, or NULL for a reference outside this family. */
XGE_API const xrtownershipfinalizationv1* xgeHostSessionOwnershipFinalizationV1(xrtownershipref ref);
/* Test whether ref is a host session that admits reads on this thread. A
 * foreign thread or a claimed or closing session is not ready. */
XGE_API bool xgeHostSessionOwnershipReadReady(xrtownershipref ref);
/* 初始化离屏渲染上下文（自带目标尺寸）。 */
XGE_API int xgeOffscreenInit(xge_offscreen pOffscreen, int iWidth, int iHeight);
/* 释放离屏渲染上下文。 */
XGE_API void xgeOffscreenUnit(xge_offscreen pOffscreen);
/* 取离屏上下文的渲染目标。 */
XGE_API xge_render_target xgeOffscreenRenderTarget(xge_offscreen pOffscreen);
/* 读回离屏渲染结果像素。 */
XGE_API int xgeOffscreenReadPixels(xge_offscreen pOffscreen, void* pPixels, int iStride);
/* 异步请求重置为空。 */
XGE_API void xgeAsyncRequestInit(xge_async_request pRequest);
/* 释放请求（未完成请求会先取消）。 */
XGE_API void xgeAsyncRequestFree(xge_async_request pRequest);
/* 取消未完成请求（回调不再触发）。 */
XGE_API int xgeAsyncRequestCancel(xge_async_request pRequest);
/* Enables worker decoding for file-backed IMAGE and TEXTURE requests only.
 * Requests handled by a registered resource provider, and FONT/SOUND requests,
 * are completed synchronously on the caller thread. Completion callbacks may
 * release their request; no request field may be read after the callback. */
XGE_API int xgeAsyncThreadingSet(int bEnabled);
/* 读取异步线程开关。 */
XGE_API int xgeAsyncThreadingGet(void);
/* Returns an XGE_ASYNC_* status. A completion callback may release pRequest. */
XGE_API int xgeAsyncPoll(xge_async_request pRequest);
/* Create an empty image request on its creator thread, clearing *out on failure.
 * All owned request factories retain codeOwner until final teardown; its hooks
 * must cover their own native return tails (see xgeSceneCreateOwnedWithCode).
 * NULL is for C hosts that independently keep the code resident. */
XGE_API int xgeAsyncImageCreateOwned(xge_async_owned* out,const xge_callback_owner_t* codeOwner);
/* Create an empty texture request with the owned request code-residency
 * contract. No texture or graphics admission is acquired until Start. */
XGE_API int xgeAsyncTextureCreateOwned(xge_async_owned* out,const xge_callback_owner_t* codeOwner);
#if XGE_ENABLE_TEXT
/* Create an empty font request with the owned request code-residency contract.
 * Register completion before Start if it must observe the synchronous load. */
XGE_API int xgeAsyncFontCreateOwned(xge_async_owned* out,const xge_callback_owner_t* codeOwner);
#endif
#if XGE_ENABLE_AUDIO
/* Create an empty sound request with the owned request code-residency contract.
 * This does not load a sound or acquire an audio engine obligation yet. */
XGE_API int xgeAsyncSoundCreateOwned(xge_async_owned* out,const xge_callback_owner_t* codeOwner);
#endif
/* On the creator thread, acquire another reference to the same request, not
 * a copy of its state or result. Clears *out on failure. */
XGE_API int xgeAsyncLoadShareOwned(xge_async_owned request,xge_async_owned* out);
/* Drop one reference. Unfinished final teardown requires the creator thread.
 * If decoding is still running, final release requests cancellation and can
 * return XGE_STATUS_DEFERRED; retry release when the worker has exited.
 * Discard this reference iff *consumed is true, even on a cleanup error. */
XGE_API int xgeAsyncLoadReleaseOwnerChecked(xge_async_owned request,bool* consumed);
/* Same release without reporting consumption. Use ReleaseOwnerChecked when
 * deciding whether a non-OK return left a reference to release. */
XGE_API int xgeAsyncLoadReleaseChecked(xge_async_owned request);
/* On the creator thread, copy the current request state without polling or
 * invoking completion. Set out->size to sizeof(*out) before calling. */
XGE_API int xgeAsyncLoadInfoGet(xge_async_owned request,xge_async_load_info_t* out);
/* Start a pending image request on its creator thread. Eligible file IO may
 * decode on a worker; provider-backed loads complete in this call. XGE_OK can
 * mean a load error was stored; inspect InfoGet or ThrowIfFailed. Invocation
 * failures are reported at the Start or Poll boundary that encounters them. */
XGE_API int xgeAsyncImageStartOwned(xge_async_owned request,const char* path,uint32_t flags);
/* Start a pending texture request on its creator/graphics owner thread. Uses
 * the image request's completion and error rules; a worker decodes pixels,
 * but Poll creates the texture on the calling thread. */
XGE_API int xgeAsyncTextureStartOwned(xge_async_owned request,const char* path,uint32_t flags);
#if XGE_ENABLE_TEXT
/* Start a pending font request on its creator/graphics owner thread. Font IO
 * and completion are synchronous even with threading enabled. Inspect the
 * stored load result separately from this call's return status. */
XGE_API int xgeAsyncFontStartOwned(xge_async_owned request,const char* path,float pixelSize);
#endif
#if XGE_ENABLE_AUDIO
/* SOUND, like the raw loader, completes on the caller/control thread.
 * The unclaimed stable Sound keeps the audio engine alive until Take/reset. */
XGE_API int xgeAsyncSoundStartOwned(xge_async_owned request,const char* path);
#endif
/* Poll on the creator thread without waiting for an active worker. If ready,
 * settle its result and deliver eligible completion. On success *status is
 * XGE_ASYNC_*, not the stored load result. A callback can release the request. */
XGE_API int xgeAsyncLoadPollOwned(xge_async_owned request,int* status);
/* Mark a pending or loading request cancelled and suppress completion. Does
 * not join a worker. Already cancelled is OK; ready or failed is unsupported. */
XGE_API int xgeAsyncLoadCancelOwned(xge_async_owned request);
/* Reset is explicit and nonblocking: active decoding/callbacks return BUSY.
 * It discards an unclaimed result and error; the callback remains registered. */
XGE_API int xgeAsyncLoadResetOwned(xge_async_owned request);
/* Return the stored failure status and install a reference to its diagnostic
 * if present. Cancellation returns XGE_ERROR_INVALID_STATE with XERR_CANCELLED;
 * other nonfailed states return XGE_OK. Does not clear the stored result. */
XGE_API int xgeAsyncLoadThrowIfFailed(xge_async_owned request);
/* Set or replace completion on the creator thread. Retain the supplied owner
 * for registration and protect the invocation through return. NULL callback
 * with NULL owner clears it; no earlier completion is replayed. An old-owner
 * drop can fail after the new registration has been installed. */
XGE_API int xgeAsyncLoadCallbackSetOwned(xge_async_owned request,xge_scene_proc callback,void* user,const xge_callback_owner_t* owner);
/* Move a ready, unclaimed image into caller storage with no live pixels.
 * A failed take leaves the image in the request. Free it with xgeImageFree. */
XGE_API int xgeAsyncImageTakeOwned(xge_async_owned request,xge_image output);
/* Move the ready texture's stable record to *output once, without copying it.
 * A failed storage adoption leaves the result unclaimed. A non-NULL output
 * owns the texture reference; release it with xgeTextureFree. */
XGE_API int xgeAsyncTextureTakeOwned(xge_async_owned request,xge_texture* output);
#if XGE_ENABLE_TEXT
/* Move the ready font's stable record to *output once, without copying or
 * allocating it. A failed storage adoption leaves the result unclaimed.
 * A non-NULL output owns the font reference; release it with xgeFontFree. */
XGE_API int xgeAsyncFontTakeOwned(xge_async_owned request,xge_font* output);
#endif
#if XGE_ENABLE_AUDIO
/* Transfers the existing owned Sound without allocation or record/PCM copy.
 * Taking twice is invalid; a failed language adoption must leave it unclaimed. */
XGE_API int xgeAsyncSoundTakeOwned(xge_async_owned request,xge_sound* output);
#endif
/* Borrow the request's graph identity without retaining it. The graph traces
 * the code owner, completion owner and stored XRT error. NULL yields an empty ref. */
XGE_API xrtownershipref xgeAsyncLoadOwnership(xge_async_owned request);
/* Get the static XRT hold/drop and collection adapter, or NULL for a ref
 * outside the owned request family. */
XGE_API const xrtownershipadapterv1* xgeAsyncLoadOwnershipAdapterV1(xrtownershipref ref);
/* Get the static collection claim-preparation hooks, or NULL for a foreign ref.
 * Preparation checks creator-thread admission and active native operations. */
XGE_API const xrtownershippreparationv1* xgeAsyncLoadOwnershipPreparationV1(xrtownershipref ref);
/* Get the static collection busy probe, or NULL for a foreign ref. A nonbusy
 * probe does not guarantee that the decoder worker has exited. */
XGE_API const xrtownershipquiescencev1* xgeAsyncLoadOwnershipQuiescenceV1(xrtownershipref ref);
/* Get the static finish and checked-drop hooks, or NULL for a foreign ref.
 * Finish releases the code owner after finalization. */
XGE_API const xrtownershipfinishv2* xgeAsyncLoadOwnershipCompletionV2(xrtownershipref ref);
/* Get the static finalization hooks, or NULL for a foreign ref. Finalization
 * can report incomplete while the cancelled worker is still exiting. */
XGE_API const xrtownershipfinalizationv1* xgeAsyncLoadOwnershipFinalizationV1(xrtownershipref ref);
/* Test whether ref belongs to this family and is outside finalization,
 * clearing and finishing states. This is not a creator-thread admission check. */
XGE_API bool xgeAsyncLoadOwnershipReadReady(xrtownershipref ref);
/* 异步解码图片（可走工作线程）。 */
XGE_API int xgeAsyncImageLoad(xge_async_request pRequest, xge_image pImage, const char* sPath, uint32_t iFlags, xge_async_proc onComplete, void* pUser);
/* 异步加载纹理（可走工作线程）。 */
XGE_API int xgeAsyncTextureLoad(xge_async_request pRequest, xge_texture pTexture, const char* sPath, uint32_t iFlags, xge_async_proc onComplete, void* pUser);
/* 异步加载字体；当前同步执行（仅图片类支持线程）。 */
#if XGE_ENABLE_TEXT
XGE_API int xgeAsyncFontLoad(xge_async_request pRequest, xge_font pFont, const char* sPath, float fSize, xge_async_proc onComplete, void* pUser);
#endif
/* 异步加载音效；当前同步执行（仅图片类支持线程）。 */
#if XGE_ENABLE_AUDIO
XGE_API int xgeAsyncSoundLoad(xge_async_request pRequest, xge_sound pSound, const char* sPath, xge_async_proc onComplete, void* pUser);
/* 初始化音频引擎（惰性设计：使用任何音频 API 前需手动调用一次）。 */
XGE_API int xgeAudioInit(void);
/* Close on the audio control/engine creator thread. Live voices or group
 * backends return BUSY without side effects; release resources and retry.
 * Legacy void entry preserves the engine and reports the checked error. */
XGE_API void xgeAudioUnit(void);
/* Shut down audio on the engine creator thread. Live voices or group
 * backends return XGE_ERROR_BUSY and leave audio running. Closing an
 * uninitialized audio engine succeeds. */
XGE_API int xgeAudioUnitChecked(void);
/* 音频引擎是否已初始化。 */
XGE_API int xgeAudioIsReady(void);
/* Immutable interleaved float PCM. Decode/info/samples/ref/free need no window,
 * audio device or engine init and may run on CPU workers with owned references.
 * Decode snapshots the descriptor before invoking cancellation. Encoded data
 * must stay valid and unchanged until return, and the clip owns the resulting
 * PCM. Error sets *out=NULL. Cancellation reports INVALID_STATE. */
XGE_API int xgeAudioClipDecodeMemory(const xge_audio_clip_decode_t *desc,xge_audio_clip **out);
/* 读取不可变音频剪辑的格式、声道、采样率与帧数信息。 */
XGE_API xge_audio_clip_info_t xgeAudioClipInfo(const xge_audio_clip *clip);
/* 借用音频剪辑的交错浮点 PCM 样本，生命周期不超过剪辑引用。 */
XGE_API const float *xgeAudioClipSamples(const xge_audio_clip *clip); /* Borrowed. */
/* Borrow the immutable interleaved PCM span. Count is scalar samples, not
 * frames or bytes. Both outputs reset on failure; caller retains the clip. */
XGE_API int xgeAudioClipGetSamples(const xge_audio_clip *clip,const float **samples,size_t *count);
/* 增加音频剪辑引用计数。 */
XGE_API int xgeAudioClipAddRef(xge_audio_clip *clip);
/* Acquire an independent reference to the same PCM without copying samples.
 * On failure *out is cleared. Release the result with xgeAudioClipFree. */
XGE_API int xgeAudioClipShareOwned(xge_audio_clip *clip,xge_audio_clip **out);
/* 释放一个音频剪辑引用，最后一个引用负责销毁资源。 */
XGE_API void xgeAudioClipFree(xge_audio_clip *clip);
/* Audio control thread; sound must be zero initialized/freed. Independent
 * cursor/loop per sound, shared clip retained until sound free. No file IO,
 * fallback or device/global listener changes; trim range uses source PCM frames. */
XGE_API int xgeSoundFromClip(xge_sound sound,const xge_sound_clip_desc_t *desc);
/* 设置引擎总音量 [0,1]。 */
XGE_API void xgeAudioSetVolume(float fVolume);
/* 读取引擎总音量。 */
XGE_API float xgeAudioGetVolume(void);
/* 设置 3D 听者位置与朝向。 */
XGE_API void xgeAudioListenerSet(const xge_audio_listener_t* pListener);
/* 读取 3D 听者状态。 */
XGE_API xge_audio_listener_t xgeAudioListenerGet(void);
/* 创建音频组（组音量与淡入淡出）。 */
XGE_API int xgeAudioGroupInit(xge_audio_group pGroup);
/* 释放音频组。 */
XGE_API void xgeAudioGroupFree(xge_audio_group pGroup);
/* Release the group's mixer reference and zero the caller's record.
 * Existing voices retain the mixer. A thread or admission error leaves
 * the record intact. */
XGE_API int xgeAudioGroupFreeChecked(xge_audio_group pGroup);
/* 设置音频组音量。 */
XGE_API void xgeAudioGroupSetVolume(xge_audio_group pGroup, float fVolume);
/* 读取音频组音量。 */
XGE_API float xgeAudioGroupGetVolume(xge_audio_group pGroup);
/* 在 iMilliseconds 毫秒内把组音量从 fFrom 渐变到 fTo。 */
XGE_API void xgeAudioGroupFade(xge_audio_group pGroup, float fFrom, float fTo, int iMilliseconds);
/* 加载音效文件（整块解码缓存）。 */
XGE_API int xgeSoundLoad(xge_sound pSound, const char* sPath);
/* 加载音效并挂到指定音频组。 */
XGE_API int xgeSoundLoadGroup(xge_sound pSound, const char* sPath, xge_audio_group pGroup);
/* Thread-safe global fallback configuration, including before Init. The path
 * is copied once; Set refuses publication during Init/Unit admission. Reads
 * hold immutable snapshots, so replacing/clearing cannot invalidate them. */
XGE_API int xgeSoundFallbackSet(const char* sPath);
/* 获取全局兜底音效。 */
XGE_API int xgeSoundFallbackGet(xge_sound pSound);
/* Thread-safe, idempotent clear, also allowed during shutdown cleanup. Cold
 * Unit clears pre-init configuration. Existing voices remain independent. */
XGE_API void xgeSoundFallbackClear(void);
/* 触发音效播放（可重叠）。 */
XGE_API int xgeSoundPlay(xge_sound pSound);
/* 停止音效全部实例。 */
XGE_API int xgeSoundStop(xge_sound pSound);
/* 暂停音效。 */
XGE_API int xgeSoundPause(xge_sound pSound);
/* 恢复音效。 */
XGE_API int xgeSoundResume(xge_sound pSound);
/* 音效引用计数加一。 */
XGE_API int xgeSoundAddRef(xge_sound pSound);
/* 音效引用计数减一，归零时释放。 */
XGE_API void xgeSoundFree(xge_sound pSound);
/* Checked release preserves a live record on wrong-thread/closed admission. */
XGE_API int xgeSoundFreeChecked(xge_sound pSound);
/* Stable owning records; *out=NULL on failure. Free with the ordinary matching
 * Sound/Music/Stream release, which also frees the final owned outer record.
 * These and all playback/group controls use the engine creator thread.
 * Existing in-place records must be zero initialized and cannot be overwritten
 * while live. Public record layouts remain unchanged. */
XGE_API int xgeSoundCreateOwned(xge_sound* out,const char* path,xge_audio_group group);
/* Independent stable Sound from one retained fallback-path snapshot. */
XGE_API int xgeSoundFallbackCreateOwned(xge_sound* out);
/* Create an owning sound that retains the clip and optional group backend.
 * A zero frame_count plays from first_frame to the end. Failure clears
 * *out; release with xgeSoundFree. */
XGE_API int xgeSoundCreateFromClipOwned(xge_sound* out,const xge_sound_clip_desc_t* desc);
/* Open nonspatial streaming music with an optional initialized group.
 * Failure clears *out; release the owning record with xgeMusicFree. */
XGE_API int xgeMusicCreateOwned(xge_music* out,const char* path,xge_audio_group group);
/* Open a positionable audio stream with an optional initialized group.
 * Failure clears *out; release the owning record with xgeStreamClose. */
XGE_API int xgeStreamCreateOwned(xge_stream* out,const char* path,xge_audio_group group);
/* Acquire another owning reference to the same playback state on the engine
 * creator thread. Only stable owning records are accepted. Release with the
 * matching Sound/Music/Stream release. On failure, *out is cleared. */
XGE_API int xgeSoundShareOwned(xge_sound sound,xge_sound* out);
/* On the creator thread, retain the same owning music record and playback
 * state. Failure clears *out. Release each reference with xgeMusicFree. */
XGE_API int xgeMusicShareOwned(xge_music music,xge_music* out);
/* On the creator thread, retain the same owning stream and playback
 * position. Failure clears *out. Release each reference with xgeStreamClose. */
XGE_API int xgeStreamShareOwned(xge_stream stream,xge_stream* out);
/* 设置循环播放。 */
XGE_API void xgeSoundSetLoop(xge_sound pSound, int bLoop);
/* 设置音效音量。 */
XGE_API void xgeSoundSetVolume(xge_sound pSound, float fVolume);
/* 设置 3D 空间位置（配合听者衰减）。 */
XGE_API void xgeSoundSetPosition(xge_sound pSound, float fX, float fY, float fZ);
/* 在 iMilliseconds 毫秒内把音量从 fFrom 渐变到 fTo。 */
XGE_API void xgeSoundFade(xge_sound pSound, float fFrom, float fTo, int iMilliseconds);
/* 音效是否有实例在播。 */
XGE_API int xgeSoundIsPlaying(xge_sound pSound);
/* 加载音乐文件；实现与 xgeSoundLoad 同构（语义分层用）。 */
XGE_API int xgeMusicLoad(xge_music pMusic, const char* sPath);
/* 加载音乐并挂到指定音频组。 */
XGE_API int xgeMusicLoadGroup(xge_music pMusic, const char* sPath, xge_audio_group pGroup);
/* 播放音乐。 */
XGE_API int xgeMusicPlay(xge_music pMusic);
/* 停止音乐。 */
XGE_API int xgeMusicStop(xge_music pMusic);
/* 暂停音乐。 */
XGE_API int xgeMusicPause(xge_music pMusic);
/* 恢复音乐。 */
XGE_API int xgeMusicResume(xge_music pMusic);
/* 释放音乐句柄。 */
XGE_API void xgeMusicFree(xge_music pMusic);
/* 设置循环播放。 */
XGE_API void xgeMusicSetLoop(xge_music pMusic, int bLoop);
/* 设置音乐音量。 */
XGE_API void xgeMusicSetVolume(xge_music pMusic, float fVolume);
/* 在 iMilliseconds 毫秒内渐变音乐音量。 */
XGE_API void xgeMusicFade(xge_music pMusic, float fFrom, float fTo, int iMilliseconds);
/* 音乐是否在播。 */
XGE_API int xgeMusicIsPlaying(xge_music pMusic);
/* 以流式解码打开长音频（边播边解码，适合 BGM 长文件）。 */
XGE_API int xgeStreamOpen(xge_stream pStream, const char* sPath);
/* 流式打开并挂到指定音频组。 */
XGE_API int xgeStreamOpenGroup(xge_stream pStream, const char* sPath, xge_audio_group pGroup);
/* 播放流。 */
XGE_API int xgeStreamPlay(xge_stream pStream);
/* 停止流。 */
XGE_API int xgeStreamStop(xge_stream pStream);
/* 暂停流。 */
XGE_API int xgeStreamPause(xge_stream pStream);
/* 恢复流。 */
XGE_API int xgeStreamResume(xge_stream pStream);
/* 关闭并释放流。 */
XGE_API void xgeStreamClose(xge_stream pStream);
/* 设置循环播放。 */
XGE_API void xgeStreamSetLoop(xge_stream pStream, int bLoop);
/* 设置流音量。 */
XGE_API void xgeStreamSetVolume(xge_stream pStream, float fVolume);
/* 设置 3D 空间位置。 */
XGE_API void xgeStreamSetPosition(xge_stream pStream, float fX, float fY, float fZ);
/* 在 iMilliseconds 毫秒内渐变流音量。 */
XGE_API void xgeStreamFade(xge_stream pStream, float fFrom, float fTo, int iMilliseconds);
/* 流是否在播。 */
XGE_API int xgeStreamIsPlaying(xge_stream pStream);
#endif
/* 迭代解码下一个 UTF-8 码点并推进 *psText；非法序列返回错误。 */
#if XGE_ENABLE_TEXT
XGE_API int xgeTextUTF8Next(const char** psText, uint32_t* pCodepoint);
/* Decode at a byte offset in a counted UTF-8 span. At the end, returns
 * XGE_OK with codepoint zero and the same offset. An embedded U+0000 advances
 * one byte. Invalid arguments or malformed UTF-8 leave both outputs intact. */
XGE_API int xgeTextUTF8Read(const char* pText, size_t iSize, size_t iOffset, uint32_t* pCodepoint, size_t* pNext);
/* 从文件解析字体 face（读取度量与命名表）；pDesc 可为 NULL。 */
XGE_API int xgeFontFaceLoad(xge_font_face* ppFace, const char* sPath, const xge_font_face_desc_t* pDesc);
/* 从内存解析字体 face。 */
XGE_API int xgeFontFaceLoadMemory(xge_font_face* ppFace, const void* pData, int iSize, const xge_font_face_desc_t* pDesc);
/* face 引用计数加一。 */
XGE_API int xgeFontFaceAddRef(xge_font_face pFace);
/* Return a new owning reference to the same face, without allocating.
 * *ppShared is cleared on failure; release a successful result with xgeFontFaceFree.
 * The caller must hold a live face reference while sharing. */
XGE_API int xgeFontFaceShareOwned(xge_font_face pFace, xge_font_face* ppShared);
/* face 引用计数减一，归零时释放。 */
XGE_API void xgeFontFaceFree(xge_font_face pFace);
/* 输出 face 静态信息（字重/宽度/斜体/家族名等）。 */
XGE_API int xgeFontFaceGetInfo(xge_font_face pFace, xge_font_face_info_t* pInfo);
/* 创建空字体族。 */
XGE_API int xgeFontFamilyCreate(xge_font_family* ppFamily);
/* 释放字体族持有的 face 引用；外部仍持有的 face 继续有效。 */
XGE_API void xgeFontFamilyFree(xge_font_family pFamily);
/* 向字体族添加候选 face。 */
XGE_API int xgeFontFamilyAddFace(xge_font_family pFamily, xge_font_face pFace);
/* 按字重解析最匹配的 face。 */
XGE_API int xgeFontFamilyResolve(xge_font_family pFamily, int iWeight, int iSlant, xge_font_face* ppFace);
/* 按字重/宽度/斜体打分解析最匹配的 face；无候选时返回 XGE_ERROR_RESOURCE_FAILED。 */
XGE_API int xgeFontFamilyResolveEx(xge_font_family pFamily, int iWeight, int iStretch, int iSlant, xge_font_face* ppFace);
/* 以 face 创建字体实例（em 或像素尺寸由 desc 指定）。 */
XGE_API int xgeFontCreate(xge_font pFont, xge_font_face pFace, const xge_font_instance_desc_t* pDesc);
/* 按像素尺寸克隆缩放现有实例；XRF 位图字体不支持缩放（XGE_ERROR_UNSUPPORTED）。 */
XGE_API int xgeFontCreateSized(xge_font pFont, xge_font pSource, float fPixelSize);
/* 一步加载 TTF/TTC 文件为指定像素尺寸的字体实例。 */
XGE_API int xgeFontLoad(xge_font pFont, const char* sPath, float fSize);
/* Resolve and load a platform-configured font. This function never runs
 * implicitly from xgeInit(); callers retain complete control over memory use.
 * Web builds return XGE_ERROR_UNSUPPORTED and require an application font. */
XGE_API int xgeFontLoadSystem(xge_font pFont, const xge_system_font_desc_t* pDesc);
/* 从内存一步加载字体实例。 */
XGE_API int xgeFontLoadMemory(xge_font pFont, const void* pData, int iSize, float fSize);
/* 加载自研 XRF 位图字体文件。 */
XGE_API int xgeFontLoadXRF(xge_font pFont, const char* sPath);
/* 从内存加载 XRF 位图字体。 */
XGE_API int xgeFontLoadXRFMemory(xge_font pFont, const void* pData, int iSize);
/* 把 TTF 字形烘焙为 XRF 数据块；*ppData 由调用方持有并负责释放。 */
XGE_API int xgeFontBuildXRFMemory(xge_font pFont, uint32_t iFirstCodepoint, uint32_t iCount, void** ppData, int* pSize);
/* 烘焙指定码点区间的字形并写出 XRF 文件。 */
XGE_API int xgeFontSaveXRF(xge_font pFont, const char* sPath, uint32_t iFirstCodepoint, uint32_t iCount);
/* TTF+XRF 成对加载：XRF 有效时直接使用，否则回退解析 TTF。 */
XGE_API int xgeFontLoadCached(xge_font pFont, const char* sTTFPath, const char* sXRFPath, float fSize, uint32_t iFirstCodepoint, uint32_t iCount);
/* 字体实例引用计数加一。 */
XGE_API int xgeFontAddRef(xge_font pFont);
/* On the graphics owner thread, return an independent reference to the same
 * graphics-owned Font. This does not allocate or duplicate the engine obligation.
 * *ppShared is cleared on failure; release a successful result with xgeFontFree.
 * The caller must hold the input alive while sharing. */
XGE_API int xgeFontShareOwned(xge_font pFont, xge_font* ppShared);
/* 字体实例引用计数减一，归零时释放。 */
XGE_API void xgeFontFree(xge_font pFont);
/* Transfer the RECORD storage to its native reference count. pFont must be an
 * individually xrt-allocated, successfully initialized record with exactly one
 * native reference. No allocation/copy occurs here. On success, the final
 * xgeFontFree also frees the record itself; never free/reuse/copy that storage.
 * On failure storage ownership is unchanged. Stack/embedded records must not
 * use this API. The font payload and ordinary draw APIs are unchanged. */
XGE_API int xgeFontAdoptStorage(xge_font pFont);
/* 设置当前字体实例的后备字体。 */
XGE_API void xgeFontSetFallback(xge_font pFont, xge_font pFallback);
/* Checked form; failure preserves the previous owning fallback reference. */
XGE_API int xgeFontSetFallbackChecked(xge_font pFont, xge_font pFallback);
/* 设置全局后备字体（缺字形时兜底）。 */
XGE_API int xgeFontFallbackSet(const char* sPath, float fSize);
/* 从内存设置全局后备字体。 */
XGE_API int xgeFontFallbackSetMemory(const void* pData, int iSize, float fSize);
/* 获取全局后备字体实例（无则返回 NULL）。 */
XGE_API int xgeFontFallbackGet(xge_font pFont, float fSize);
/* 按尺寸与标志获取全局后备字体实例，惰性创建。 */
XGE_API int xgeFontFallbackGetEx(xge_font pFont, float fSize, uint32_t iFlags);
/* 清除全局后备字体。 */
XGE_API void xgeFontFallbackClear(void);
/* 输出字体度量（行高/基线/升部降部等）。 */
XGE_API int xgeFontGetMetrics(xge_font pFont, xge_font_metrics_t* pMetrics);
/* 输出字形图集缓存统计。 */
XGE_API int xgeFontCacheGetStats(xge_font pFont, xge_font_cache_stats_t* pStats);
/* 清空字形图集缓存。 */
XGE_API void xgeFontCacheClear(xge_font pFont);
/* 按码点取字形度量（含步进宽度）；含后备链解析。 */
XGE_API int xgeFontGlyphGet(xge_font pFont, uint32_t iCodepoint, xge_glyph_metrics_t* pMetrics);
/* 按字形索引取字形度量（不走后备链）。 */
XGE_API int xgeFontGlyphGetByIndex(xge_font pFont, int iGlyph, xge_glyph_metrics_t* pMetrics);
/* 按码点光栅化字形位图；用后需 xgeGlyphBitmapFree 释放。 */
XGE_API int xgeFontGlyphRasterize(xge_font pFont, uint32_t iCodepoint, xge_glyph_bitmap_t* pBitmap);
/* 按字形索引光栅化位图；用后需 xgeGlyphBitmapFree 释放。 */
XGE_API int xgeFontGlyphRasterizeByIndex(xge_font pFont, int iGlyph, xge_glyph_bitmap_t* pBitmap);
/* 按码点经图集缓存取字形（返回图集子矩形，自动入图集）。 */
XGE_API int xgeFontGlyphAtlasGet(xge_font pFont, uint32_t iCodepoint, xge_glyph_t* pGlyph);
/* 按字形索引经图集缓存取字形。 */
XGE_API int xgeFontGlyphAtlasGetByIndex(xge_font pFont, int iGlyph, xge_glyph_t* pGlyph);
/* 释放 xgeFontGlyphRasterize* 输出的位图。 */
XGE_API void xgeGlyphBitmapFree(xge_glyph_bitmap_t* pBitmap);
#endif
/* 创建空 emoji 包。 */
#if XGE_ENABLE_EMOJI
XGE_API int xgeEmojiPackCreate(xge_emoji_pack* ppPack);
/* 加载内置 emoji 包（Twemoji 核心，Zstd 压缩）。 */
XGE_API int xgeEmojiPackLoadBuiltin(xge_emoji_pack* ppPack);
/* emoji 包引用计数加一。 */
XGE_API int xgeEmojiPackAddRef(xge_emoji_pack pPack);
/* Acquires an independent owned reference and clears the output on failure. */
XGE_API int xgeEmojiPackShareOwned(xge_emoji_pack pPack, xge_emoji_pack* ppShared);
/* emoji 包引用计数减一，归零时释放。 */
XGE_API void xgeEmojiPackFree(xge_emoji_pack pPack);
/* 向包添加一个 SVG emoji（sSequence 为码点序列）；*pEmojiId 输出编号。 */
XGE_API int xgeEmojiPackAddSvgMemory(xge_emoji_pack pPack, const char* sSequence, const void* pSvgData, int iSvgSize, const xge_emoji_metrics_t* pMetrics, uint32_t* pEmojiId);
/* 在文本头部做 emoji 最长匹配（Trie 检索）。 */
XGE_API int xgeEmojiPackMatch(xge_emoji_pack pPack, const char* sText, int iTextSize, xge_emoji_match_t* pMatch);
/* Returns 1 on a prefix match, 0 with an empty result on miss, or a negative error. */
XGE_API int xgeEmojiPackFind(xge_emoji_pack pPack, const char* sText, int iTextSize, xge_emoji_match_t* pMatch);
/* 设为全局默认 emoji 包（文本整形时使用）。 */
XGE_API int xgeEmojiPackSetDefault(xge_emoji_pack pPack);
/* 获取全局默认 emoji 包。 */
XGE_API int xgeEmojiPackGetDefault(xge_emoji_pack* ppPack);
/* 清除全局默认 emoji 包。 */
XGE_API void xgeEmojiPackClearDefault(void);
#endif
/* 整形 UTF-8 文本为字形 run（kerning/emoji 识别由 desc 开关）。 */
#if XGE_ENABLE_TEXT
XGE_API int xgeTextShape(const xge_text_shape_desc_t* pDesc, xge_glyph_run_t* pRun);
/* Shape to an immutable heap run; clears *out on failure. Every retained font
 * must own its record. The descriptor, UTF-8 text and context are read during
 * the call only. Release the run with xgeGlyphRunFree; do not copy the record. */
XGE_API int xgeTextShapeOwned(xge_glyph_run_t** out,const xge_text_shape_desc_t* desc);
/* Retain a live TextShapeOwned result. Returns the new count, or zero for
 * an invalid run or overflow; the count is not atomic. */
XGE_API int xgeGlyphRunAddRef(const xge_glyph_run_t* run);
/* Borrow the immutable glyph array of a TextShapeOwned result. Keep a run
 * reference while using it. Both outputs are required; failure clears any
 * supplied outputs to NULL and zero. Count is in glyph records, not bytes. */
XGE_API int xgeGlyphRunGetGlyphs(const xge_glyph_run_t* run,const xge_glyph_position_t** data,size_t* count);
/* Borrow the run's interior caret records, which may be empty on success.
 * Requires a live owned run and both outputs. Failure clears any supplied
 * outputs to NULL and zero. Keep a run reference while reading the array. */
XGE_API int xgeGlyphRunGetCarets(const xge_glyph_run_t* run,const xge_glyph_caret_t** data,size_t* count);
/* Get the font at a zero-based glyph array index, not a text offset. Clears
 * *out on failure; success gives an independent xgeFontFree reference or NULL
 * for an item without a font. */
XGE_API int xgeGlyphRunGetFont(const xge_glyph_run_t* run,size_t index,xge_font* out);
/* Rasterize a code point, following the font's fallback chain on missing
 * glyphs. *out is NULL on failure. The owned bitmap does not retain font;
 * release the result with xgeGlyphBitmapResourceFree. */
XGE_API int xgeFontGlyphRasterizeOwned(xge_glyph_bitmap_resource* out,xge_font font,uint32_t codepoint);
/* Rasterize a glyph index in the given outline font without fallback lookup.
 * *out is NULL on failure. Release the independent result with
 * xgeGlyphBitmapResourceFree. */
XGE_API int xgeFontGlyphRasterizeByIndexOwned(xge_glyph_bitmap_resource* out,xge_font font,int index);
/* Retain a live bitmap resource. Returns the new count, or zero for NULL
 * or overflow; the count is not atomic. */
XGE_API int xgeGlyphBitmapResourceAddRef(xge_glyph_bitmap_resource bitmap);
/* Drop one reference; the final drop frees both pixels and the resource.
 * NULL is allowed. Do not free a pixel view separately. */
XGE_API void xgeGlyphBitmapResourceFree(xge_glyph_bitmap_resource bitmap);
/* Copy bitmap metrics, format and pixel byte count. Initialize info->iSize
 * to sizeof(*info); failure leaves the supplied record unchanged. */
XGE_API int xgeGlyphBitmapResourceGetInfo(xge_glyph_bitmap_resource bitmap,xge_glyph_bitmap_info_t* info);
/* Borrow bitmap bytes while retaining the resource. Count is stride times
 * height in bytes and may be zero. Both outputs are required; failure clears
 * any supplied outputs to NULL and zero. */
XGE_API int xgeGlyphBitmapResourceGetPixels(xge_glyph_bitmap_resource bitmap,const unsigned char** data,size_t* count);
/* Drop one owned run reference, freeing the record and its arrays on the
 * final drop. For a caller-storage run, free its contents and zero the record
 * without freeing the record itself. NULL is allowed. */
XGE_API void xgeGlyphRunFree(xge_glyph_run_t* pRun);
/* Return owned run storage in bytes; shared fonts and atlas resources are excluded. */
XGE_API size_t xgeGlyphRunRetainedBytes(const xge_glyph_run_t* pRun);
/* 测量字形 run 的包围盒与总步进。 */
XGE_API xge_vec2_t xgeGlyphRunMeasure(const xge_glyph_run_t* pRun);
/* 命中测试：输出命中的 cluster 与是否处于后半边界。 */
XGE_API int xgeGlyphRunHitTest(const xge_glyph_run_t* pRun, float fX, float fY, uint32_t* pCluster, int* pTrailing);
/* 按图集绘制字形 run。 */
XGE_API void xgeGlyphRunDraw(const xge_glyph_run_t* pRun, float fX, float fY, uint32_t iColor, uint32_t iFlags);
/* 按 cluster 分段绘制字形 run（支持逐段着色）。 */
XGE_API void xgeGlyphRunDrawSpans(const xge_glyph_run_t* pRun, float fX, float fY, uint32_t iColor, uint32_t iFlags, const xge_text_paint_span_t* pSpans, int iSpanCount);
/* 绘制字形 run 并叠加装饰线（下划线/上划线/删除线/波浪线等）。 */
XGE_API void xgeGlyphRunDrawDecorated(const xge_glyph_run_t* pRun, float fX, float fY, uint32_t iColor, uint32_t iFlags, const xge_text_decoration_t* pDecorations, int iDecorationCount);
#endif
/* 把 TrueType 字形轮廓追加为 ShapeEx 路径（文本矢量化）。 */
#if XGE_ENABLE_TEXT && XGE_ENABLE_SHAPE_EX
XGE_API int xgeFontGlyphOutlineAppendShapeEx(xge_font pFont, int iGlyph, xge_shape_ex pShape, float fPenX, float fBaselineY);
/* 把字形 run 全部轮廓追加为 ShapeEx 路径。 */
XGE_API int xgeGlyphRunAppendShapeEx(const xge_glyph_run_t* pRun, xge_shape_ex pShape, float fX, float fY);
#endif
/* 测量单行文本宽度（像素）。 */
#if XGE_ENABLE_TEXT
XGE_API xge_vec2_t xgeTextMeasure(xge_font pFont, const char* sText);
/* 在基线 (fX,fY) 绘制单行文本。 */
XGE_API void xgeTextDraw(xge_font pFont, const char* sText, float fX, float fY, uint32_t iColor);
/* 在矩形内绘制文本（按矩形约束排版）。 */
XGE_API void xgeTextDrawRect(xge_font pFont, const char* sText, xge_rect_t tRect, uint32_t iColor, uint32_t iFlags);
#endif
/* 解码图像文件到内存位图（RGBA8）。 */
XGE_API int xgeImageLoad(xge_image pImage, const char* sPath);
/* 解码图像文件；iFlags 控制加载选项。 */
XGE_API int xgeImageLoadEx(xge_image pImage, const char* sPath, uint32_t iFlags);
/* 从内存解码图像。 */
XGE_API int xgeImageLoadMemory(xge_image pImage, const void* pData, int iSize);
/* 从内存解码图像；iFlags 控制加载选项。 */
XGE_API int xgeImageLoadMemoryEx(xge_image pImage, const void* pData, int iSize, uint32_t iFlags);
/* Read encoded dimensions without allocating the decoded pixel buffer. */
XGE_API int xgeImageInfoMemory(const void* pData, int iSize, int* pWidth, int* pHeight);
/* 取图像像素首地址（调用方只读）。 */
XGE_API void* xgeImageGetPixels(xge_image pImage);
/* Borrow a checked read-only byte span for RGBA8/A8 storage. Nonpositive
 * stride means tight rows. The span includes inter-row padding but excludes
 * padding after the last row. Caller-provided C images must supply valid,
 * initialized backing through that last row and exclusive image access.
 * No pixel allocation/copy; the borrow ends at image release or mutation.
 * Failure clears a non-NULL output; another format returns UNSUPPORTED. */
XGE_API int xgeImageGetPixelView(const xge_image_t* pImage, xbytesview* pView);
/* The visitor receives the original bytes for the duration of this call.
 * Native callers must keep the Image alive and must not free or modify its
 * storage through raw C APIs until the visitor returns. Nested reads are
 * allowed. The visitor's status is returned unchanged. */
typedef int (*xge_image_pixel_visit_proc)(const xbytesview* pView, void* pUser);
/* Invoke a non-NULL visitor synchronously with the checked RGBA8/A8 view from
 * xgeImageGetPixelView. Invalid images are rejected before the visitor runs.
 * On this thread, xgeImagePremultiplyManaged returns BUSY for the same image
 * during the visit; this guard does not protect raw APIs or other threads. */
XGE_API int xgeImageVisitPixels(const xge_image_t* pImage,
	xge_image_pixel_visit_proc pVisit, void* pUser);
/* Read one byte from a live span. On failure the output is unchanged. */
XGE_API int xgeImagePixelViewReadByte(const xbytesview* pView, size_t iOffset, unsigned char* pByte);
/* Copy that exact span into caller storage; capacity is bytes, not pixels.
 * A short destination returns BUFFER_TOO_SMALL before any write. Excess
 * destination bytes and image metadata are unchanged. Valid writable output
 * may overlap the source (memmove semantics); otherwise pixels are untouched.
 * No allocation or XRT call. */
XGE_API int xgeImageCopyPixels(const xge_image_t* pImage, void* pOutput, size_t iCapacity);
/* Multiply RGBA8 RGB by alpha in place; every call repeats the transform.
 * Positive stride must fit a complete row; nonpositive stride means tight.
 * Row padding is untouched and final-row padding is not required. NULL,
 * invalid geometry/stride or another pixel format is a no-op. The caller
 * supplies writable storage through the last row and exclusive image access. */
XGE_API void xgeImagePremultiply(xge_image pImage);
/* State-aware RGBA8 conversion. Straight or unmarked input is converted once;
 * valid already-premultiplied input succeeds without pixel writes. Geometry
 * is checked before either outcome. Invalid storage/geometry or contradictory
 * alpha flags returns INVALID_ARGUMENT; another format returns UNSUPPORTED.
 * Failure leaves pixels/flags unchanged. The storage/access contract above
 * applies, and unrelated flag bits are preserved. No allocation or XRT call. */
XGE_API int xgeImagePremultiplyChecked(xge_image pImage);
/* Checked conversion for managed images. A pixel visitor on this image
 * prevents mutation and returns BUSY. The usual caller-exclusive access
 * contract applies across threads. */
XGE_API int xgeImagePremultiplyManaged(xge_image pImage);
/* 把像素缓冲写出为 PNG 文件。 */
XGE_API int xgeImageSavePNG(const char* sPath, int iWidth, int iHeight, const void* pPixels, int iStride);
/* pPixels are straight RGBA by default. Pass XGE_IMAGE_PREMULTIPLIED when
 * saving premultiplied RGBA, such as an external render-target capture. */
XGE_API int xgeImageSavePNGEx(const char* sPath, int iWidth, int iHeight, const void* pPixels, int iStride, uint32_t iFlags);
/* Encode RGBA8 pixels to a PNG byte buffer owned by the caller (xrtFree).
 * Straight alpha is the default; PREMULTIPLIED is converted before encoding.
 * The filtered RGBA input is limited to 256 MiB. On failure, outputs are
 * reset to NULL/zero. */
XGE_API int xgeImageEncodePNGEx(int iWidth, int iHeight, const void* pPixels,
	int iStride, uint32_t iFlags, void** ppData, size_t* pSize);
/* 用默认直通 alpha 策略编码 RGBA8 PNG；返回缓冲由调用方 xrtFree。 */
XGE_API int xgeImageEncodePNG(int iWidth, int iHeight, const void* pPixels,
	int iStride, void** ppData, size_t* pSize);
/* 释放图像位图。 */
XGE_API void xgeImageFree(xge_image pImage);
/* pTexture must be zero-initialized before first use and freed before reuse.
 * Creating over a live texture returns XGE_ERROR_INVALID_STATE. */
XGE_API int xgeTextureCreateRGBA(xge_texture pTexture, int iWidth, int iHeight, const void* pPixels);
/* Create from RGBA pixels with XGE_TEXTURE_COMPRESS_* flags. Updates and CPU
 * readback retain their existing RGBA semantics. Unsupported packing falls back. */
XGE_API int xgeTextureCreateRGBAEx(xge_texture pTexture, int iWidth, int iHeight, const void* pPixels, uint32_t iFlags);
/* Query actual storage without making it a requirement for ordinary drawing. */
XGE_API int xgeTextureGetStorageInfo(xge_texture pTexture, xge_texture_storage_info_t* pInfo);
/* 创建 YUV420P 三平面视频纹理。 */
XGE_API int xgeTextureCreateYUV420P(xge_texture pTexture, int iWidth, int iHeight);
/* 以解码图像创建纹理。 */
XGE_API int xgeTextureCreateFromImage(xge_texture pTexture, const xge_image_t* pImage);
/* Create from decoded pixels with an explicit texture compression policy. */
XGE_API int xgeTextureCreateFromImageEx(xge_texture pTexture, const xge_image_t* pImage, uint32_t iFlags);
/* 从文件加载并创建纹理（stb 解码，支持常见 PNG/JPG 等）。 */
XGE_API int xgeTextureLoad(xge_texture pTexture, const char* sPath);
/* 从文件加载纹理；iFlags 可组合 XGE_IMAGE_* 与 XGE_TEXTURE_COMPRESS_*。 */
XGE_API int xgeTextureLoadEx(xge_texture pTexture, const char* sPath, uint32_t iFlags);
/* 从内存解码创建纹理。 */
XGE_API int xgeTextureLoadMemory(xge_texture pTexture, const void* pData, int iSize);
/* 从内存解码创建纹理；iFlags 可组合 XGE_IMAGE_* 与 XGE_TEXTURE_COMPRESS_*。 */
XGE_API int xgeTextureLoadMemoryEx(xge_texture pTexture, const void* pData, int iSize, uint32_t iFlags);
/* 纹理引用计数加一。 */
XGE_API int xgeTextureAddRef(xge_texture pTexture);
/* Obtain an independent reference to an owned texture or an owned target's
 * attachment. Creator thread only. Release with xgeTextureFree. */
XGE_API int xgeTextureShareOwned(xge_texture pTexture, xge_texture* ppShared);
/* 更新纹理子区域（脏区上传，行距 iStride 字节）。 */
XGE_API int xgeTextureUpdateRGBA(xge_texture pTexture, int iX, int iY, int iWidth, int iHeight, const void* pPixels, int iStride);
/* Capacity-checked variants validate every row before reading/writing pixels.
 * The final row needs no trailing stride padding; nonpositive stride is tight.
 * Pixel ranges must be valid and disjoint from the texture's private storage.
 * A GPU error can leave partially committed pixels; these are not transactions. */
XGE_API int xgeTextureUpdateRGBASized(xge_texture texture,int x,int y,int width,int height,const void* pixels,size_t bytes,int stride);
/* 更新 YUV420P 三平面（各自独立行距）。 */
XGE_API int xgeTextureUpdateYUV420P(xge_texture pTexture, const void* pY, int iStrideY, const void* pU, int iStrideU, const void* pV, int iStrideV);
/* Replace all three YUV420P planes from separate byte spans. U and V have
 * half the luma dimensions rounded up. Each nonpositive stride means tight
 * rows, and the final row needs no padding. A bad layout returns
 * INVALID_ARGUMENT before any write. A GPU failure can follow CPU copies
 * and partial upload; the update is not transactional. */
XGE_API int xgeTextureUpdateYUV420PSized(xge_texture texture,const void* y,size_t bytesY,int strideY,const void* u,size_t bytesU,int strideU,const void* v,size_t bytesV,int strideV);
/* 重置采样参数为默认（线性过滤/夹持寻址）。 */
XGE_API xge_sampler_t xgeSamplerDefault(void);
/* 设置采样参数（过滤/寻址）。 */
XGE_API int xgeTextureSetSampler(xge_texture pTexture, const xge_sampler_t* pSampler);
/* 读取当前采样参数。 */
XGE_API xge_sampler_t xgeTextureGetSampler(xge_texture pTexture);
/* 设置全局兜底纹理（纹理加载失败时替代）。 */
XGE_API int xgeTextureFallbackSetRGBA(int iWidth, int iHeight, const void* pPixels);
/* Failed replacement preserves the previous fallback, including queued upload. */
XGE_API int xgeTextureFallbackSetRGBASized(int width,int height,const void* pixels,size_t bytes);
/* 获取全局兜底纹理实例。 */
XGE_API int xgeTextureFallbackGet(xge_texture pTexture);
/* 清除全局兜底纹理。 */
XGE_API void xgeTextureFallbackClear(void);
/* 将纹理加入延迟上传队列（GL 未就绪时挂起，帧内自动 flush）。 */
XGE_API int xgeTextureUploadQueue(xge_texture pTexture);
/* 立即冲刷全部待上传纹理队列。 */
XGE_API int xgeTextureUploadFlush(void);
/* SDK 3 image-coordinate contract; compare with XGE_TEXTURE_COORDINATE_CONTRACT. */
XGE_API int xgeTextureCoordinateContract(void);
/* Inspect native storage mapping; never needed for standard image drawing. */
XGE_API xge_texture_uv_transform_t xgeTextureUVTransform(const xge_texture_t* pTexture);
/* 将逻辑 UV 映射为纹理原生存储使用的 UV。 */
XGE_API xge_vec2_t xgeTextureMapUV(const xge_texture_t* pTexture, xge_vec2_t tUV);
/* 读回 top-down CPU 影子副本；GPU 渲染目标须用 xgeRenderTargetReadPixels。 */
XGE_API int xgeTextureReadPixels(xge_texture pTexture, void* pPixels, int iStride);
/* Copy top-down RGBA8 rows from the CPU shadow without alpha conversion.
 * Nonpositive stride means width*4; capacity must reach the last row's
 * pixels, not its trailing padding. Bad destination layout returns
 * INVALID_ARGUMENT. Render-target textures return INVALID_STATE; read
 * through xgeRenderTargetReadPixelsSized instead. */
XGE_API int xgeTextureReadPixelsSized(xge_texture texture,void* pixels,size_t bytes,int stride);
/* 纹理引用计数减一，归零时释放。 */
XGE_API void xgeTextureFree(xge_texture pTexture);
/* Same record-storage transfer contract as xgeFontAdoptStorage. Sharing via
 * xgeTextureAddRef keeps BOTH the resource and the adopted record alive until
 * the final xgeTextureFree. No public record layout or drawing ABI changes. */
XGE_API int xgeTextureAdoptStorage(xge_texture pTexture);
/* Includes a retained texture aggregated into a native owned RenderTarget. */
XGE_API bool xgeTextureIsOwned(const xge_texture_t* texture);
/* 绑定窗口帧缓冲为渲染目标。 */
XGE_API int xgeRenderTargetWindow(xge_render_target pTarget);
/* 创建 FBO 离屏渲染目标。 */
XGE_API int xgeRenderTargetCreate(xge_render_target pTarget, int iWidth, int iHeight);
/* 调整渲染目标尺寸（内容不保留）。 */
XGE_API int xgeRenderTargetResize(xge_render_target pTarget, int iWidth, int iHeight);
/* 把窗口帧缓冲指定区域捕获为渲染目标内容（截图/审计用）。 */
XGE_API int xgeRenderTargetCaptureCurrent(xge_render_target pTarget, int iSrcX, int iSrcY);
/* 读回 top-down straight RGBA8（左上原点，行距 iStride 字节）。 */
XGE_API int xgeRenderTargetReadPixels(xge_render_target pTarget, void* pPixels, int iStride);
/* 取逻辑图片纹理；直接绘制即可，不要为渲染目标添加 FLIP_Y。 */
XGE_API xge_texture xgeRenderTargetTexture(xge_render_target pTarget);
/* 释放渲染目标。 */
XGE_API void xgeRenderTargetFree(xge_render_target pTarget);
/* Increment the native owned target's non-atomic reference count on the
 * graphics thread. Returns the new count, or 0 for NULL, a non-owned target,
 * or a saturated count. Balance each success with one release. */
XGE_API int xgeRenderTargetAddRef(xge_render_target target);
/* Share a native owned target on its creator thread. Release the reference
 * with xgeRenderTargetReleaseOwnerChecked. */
XGE_API int xgeRenderTargetShareOwned(xge_render_target pTarget, xge_render_target* ppShared);
/* Release one native owner on the graphics thread. The last release returns
 * BUSY without consuming it while passes are active or the target texture
 * is retained. The required consumed output is authoritative even on error:
 * final disposal sets it before releasing the graphics lifetime reservation. */
XGE_API int xgeRenderTargetReleaseOwnerChecked(xge_render_target target,bool* consumed);
/* Read top-down straight RGBA8 into caller storage. Nonpositive stride means
 * width*4; capacity must cover (height-1)*stride + width*4 using the effective
 * stride. Bad destination layout returns INVALID_ARGUMENT before readback.
 * Use with running graphics; a render-target texture's CPU shadow is not a
 * substitute for GPU readback. */
XGE_API int xgeRenderTargetReadPixelsSized(xge_render_target target,void* pixels,size_t capacity,int stride);
/* Top-first, tightly packed straight RGBA. Release the returned data with
 * xrtFree. Both outputs are cleared on failure when provided. */
XGE_API int xgeRenderTargetReadPixelsOwned(xge_render_target target,void** pixels,size_t* size);
/* 创建 GPU 缓冲（顶点/索引）；XGE_BUFFER_UNIFORM 当前不支持。 */
XGE_API int xgeBufferCreate(xge_buffer pBuffer, int iType, int iUsage, const void* pData, int iSize);
/* 更新缓冲区间数据。 */
XGE_API int xgeBufferUpdate(xge_buffer pBuffer, int iOffset, const void* pData, int iSize);
/* 上传缓冲到 GPU。 */
XGE_API int xgeBufferUpload(xge_buffer pBuffer);
/* 释放缓冲。 */
XGE_API void xgeBufferFree(xge_buffer pBuffer);
/* 初始化 pass 描述（目标/清除标志/清除色）。 */
XGE_API void xgePassInit(xge_pass pPass, xge_render_target pTarget, uint32_t iClearFlags, uint32_t iClearColor);
/* 进入 pass：切换目标、视口并按标志清屏，保存现场。 */
XGE_API int xgePassBegin(xge_pass pPass);
/* 退出 pass：恢复进入前的帧缓冲/视口/裁剪现场。 */
XGE_API int xgePassEnd(xge_pass pPass);
/* Pure nonblocking metadata queries. Busy admission preserves diagnostics. */
XGE_API bool xgePassIsIdle(void);
/* Nonblocking: true only for the fully active top pass on this thread.
 * NULL, a covered or transitioning pass, and lock contention return false
 * without changing diagnostics. */
XGE_API bool xgePassIsCurrent(const xge_pass_t* pPass);
/* Native owned factories publish only on success. Their graphics admission is
 * held before allocation/native work and until final release. Creation is on
 * the engine thread; live pre-Init owned records establish that same thread.
 * Do not copy an
 * owned record or pass it back to a caller-storage initializer. */
XGE_API int xgeTextureCreateRGBAOwned(xge_texture* out,int width,int height,const void* pixels,size_t bytes);
/* Copy tightly packed RGBA8 using XGE_TEXTURE_COMPRESS_* flags. For positive
 * dimensions with width*height*4 <= INT32_MAX, a non-NULL source needs at
 * least that many bytes; NULL with zero bytes creates zeroed pixels. Clears
 * *out on failure; release the texture with xgeTextureFree. */
XGE_API int xgeTextureCreateRGBAExOwned(xge_texture* out,int width,int height,const void* pixels,size_t bytes,uint32_t flags);
/* Decode the memory span synchronously with premultiplied alpha by default.
 * Fallback and output ownership are as in xgeTextureLoadMemoryExOwned. */
XGE_API int xgeTextureLoadMemoryOwned(xge_texture* out,const void* data,int bytes);
/* Decode the encoded byte span synchronously; the input is not retained.
 * Flags select image alpha and texture compression. A decode or creation
 * failure may instead return a texture marked XGE_TEXTURE_FALLBACK. Clears
 * *out on failure; release either result with xgeTextureFree. */
XGE_API int xgeTextureLoadMemoryExOwned(xge_texture* out,const void* data,int bytes,uint32_t flags);
/* Load an image resource synchronously with premultiplied alpha by default.
 * Fallback and output ownership are as in xgeTextureLoadExOwned. */
XGE_API int xgeTextureLoadOwned(xge_texture* out,const char* path);
/* Resolve path through xgeResourceLoad, then decode and create a texture with
 * the requested image alpha and compression flags. Load or creation errors
 * may instead yield a texture marked XGE_TEXTURE_FALLBACK. Clears *out on
 * failure; release either result with xgeTextureFree. */
XGE_API int xgeTextureLoadExOwned(xge_texture* out,const char* path,uint32_t flags);
/* Copy an image's tightly packed RGBA8 pixels. The source is not retained;
 * stride, format and alpha metadata are not consulted, so supply packed
 * RGBA8 in the desired alpha representation. Flags select compression.
 * Clears *out on failure; release with xgeTextureFree. */
XGE_API int xgeTextureCreateFromImageOwned(xge_texture* out,const xge_image_t* image,uint32_t flags);
/* Allocate YUV420P with luma initialized to 0 and chroma to 128. Odd sizes
 * round each chroma dimension up. Clears *out on failure; update with
 * xgeTextureUpdateYUV420PSized and release with xgeTextureFree. */
XGE_API int xgeTextureCreateYUV420POwned(xge_texture* out,int width,int height);
/* Create an independent copy of the configured fallback, not an alias.
 * With no usable fallback returns RESOURCE_FAILED. Clears *out on failure;
 * release the copy with xgeTextureFree. */
XGE_API int xgeTextureFallbackGetOwned(xge_texture* out);
/* Allocate a buffer with a positive byte size, copying data or zero-filling
 * if NULL. Vertex/index data upload at creation when graphics is running;
 * uniform storage is CPU-only (upload returns UNSUPPORTED). Clears *out on
 * failure; release with xgeBufferFree. */
XGE_API int xgeBufferCreateOwned(xge_buffer* out,int kind,int usage,const void* data,int bytes);
#if XGE_ENABLE_2D
/* Copy nonempty vertex and uint16_t index arrays into an owned 2D mesh. Each
 * index must be below vertex_count. Creation does not upload the mesh.
 * Clears *out on failure; release with xgeMeshFree. */
XGE_API int xgeMeshCreateOwned(xge_mesh* out,const xge_vertex_t* vertices,int vertex_count,const uint16_t* indices,int index_count,uint32_t flags);
#endif
/* Compile and link NUL-terminated vertex and fragment sources synchronously
 * with running graphics. The sources are not retained. Clears *out on
 * failure; release the linked shader with xgeShaderFree. */
XGE_API int xgeShaderCreateOwned(xge_shader* out,const char* vertex,const char* fragment);
/* Retain the cached shader for key, compiling on a miss. Define names and
 * count are validated even on a hit, but valid defines affect only the first
 * compilation for that key. Clears *out on failure. Release the reference
 * with xgeShaderFree; it remains valid after xgeShaderVariantSetFree. */
XGE_API int xgeShaderVariantGetOwned(xge_shader_variant_set set,uint32_t key,const xge_shader_define_t* defines,int count,xge_shader* out);
/* Create an owned texture-backed target of positive dimensions. Its
 * framebuffer is prepared immediately when graphics is running and lazily
 * otherwise. Clears *out on failure; release with
 * xgeRenderTargetReleaseOwnerChecked. */
XGE_API int xgeRenderTargetCreateOwned(xge_render_target* out,int width,int height);
/* Create an owned descriptor of the window framebuffer at its current size.
 * Requires an initialized engine; does not create or own the window or a
 * color texture. Clears *out on failure; release with
 * xgeRenderTargetReleaseOwnerChecked. */
XGE_API int xgeRenderTargetWindowOwned(xge_render_target* out);
/* Allocate an inactive pass on the graphics thread and retain one reference
 * to a native owned target until pass release. NULL, non-owned or saturated
 * targets return INVALID_STATE. Clears *out on failure. Call xgePassBegin
 * to activate the pass and apply the requested clear. */
XGE_API int xgePassCreateOwned(xge_pass* out,xge_render_target target,uint32_t clear_flags,uint32_t clear_color);
/* Non-LIFO active releases return BUSY without consumption; a current pass is
 * ended before release. A failing End can consume the owner: check consumed. */
XGE_API int xgePassReleaseOwnerChecked(xge_pass pass,bool* consumed);
/* Void release of an owned pass; NULL is a no-op. On failure supplies
 * XERR_STATE if no diagnostic is set. Use xgePassReleaseOwnerChecked when
 * the caller needs to know whether the handle was consumed. */
XGE_API void xgePassFree(xge_pass pass);
#if XGE_ENABLE_TEXT
/* Owned font factories run on the graphics owner thread, clear *out on
 * failure, and return one reference to release with xgeFontFree. Load a face
 * from a resource path at positive pixel size; an ordinary load failure may
 * use the configured global fallback. */
XGE_API int xgeFontLoadOwned(xge_font* out,const char* path,float size);
/* Load an owned font from bytes at positive pixel size. The face copies the
 * input; the caller can release data on return. No global fallback on error. */
XGE_API int xgeFontLoadMemoryOwned(xge_font* out,const void* data,int bytes,float size);
/* Load an owned platform system font. NULL desc selects the default UI role;
 * zero pixel size requests the platform default size. Unsupported platforms
 * can return XGE_ERROR_UNSUPPORTED. The descriptor is call-scoped. */
XGE_API int xgeFontLoadSystemOwned(xge_font* out,const xge_system_font_desc_t* desc);
/* Create an owned instance at positive pixel size, retaining the source face
 * and preserving its EM-sizing flag, but not sharing the source instance's
 * atlas. A live source with an outline face is required. */
XGE_API int xgeFontCreateSizedOwned(xge_font* out,xge_font source,float size);
/* Native owned-record creation; desc is call-scoped and the face is retained. */
XGE_API int xgeFontCreateOwned(xge_font* out,xge_font_face face,const xge_font_instance_desc_t* desc);
/* Load an owned bitmap font from an XRF resource. Size and atlas contents
 * come from the resource; no outline face is loaded. */
XGE_API int xgeFontLoadXRFOwned(xge_font* out,const char* path);
/* Load an owned XRF bitmap font from memory. Decoded atlas and glyph data
 * are owned by the font; the input bytes are not retained. */
XGE_API int xgeFontLoadXRFMemoryOwned(xge_font* out,const void* data,int bytes);
/* Load the XRF cache with the outline face when compatible. A missing or
 * unusable cache can fall back to an outline load and a write to xrf for the
 * range starting at first with count code points. Some cache errors are fatal. */
XGE_API int xgeFontLoadCachedOwned(xge_font* out,const char* ttf,const char* xrf,float size,uint32_t first,uint32_t count);
/* Create a new owned instance of the configured global fallback face at
 * size with flags. Reports XGE_ERROR_RESOURCE_FAILED when no face is set. */
XGE_API int xgeFontFallbackGetOwned(xge_font* out,float size,uint32_t flags);
/* Test whether a font record is native-refcount-owned, including CPU-owned
 * cache records. Does not retain the font or imply graphics ownership. */
XGE_API bool xgeFontIsOwned(const xge_font_t* font);
#endif
/* 编译顶点+片段着色器对。 */
XGE_API int xgeShaderCreate(xge_shader pShader, const char* sVertexSource, const char* sFragmentSource);
/* 着色器引用计数加一。 */
XGE_API int xgeShaderAddRef(xge_shader pShader);
/* Share a native owned shader or variant on its creator thread. Release
 * with xgeShaderFree. */
XGE_API int xgeShaderShareOwned(xge_shader pShader, xge_shader* ppShared);
/* 着色器引用计数减一，归零时释放。 */
XGE_API void xgeShaderFree(xge_shader pShader);
/* 按名称设置 int uniform。 */
XGE_API int xgeShaderUniform1i(xge_shader pShader, const char* sName, int iX);
/* 按名称设置 float uniform。 */
XGE_API int xgeShaderUniform1f(xge_shader pShader, const char* sName, float fX);
/* 按名称设置 vec2 uniform。 */
XGE_API int xgeShaderUniform2f(xge_shader pShader, const char* sName, float fX, float fY);
/* 按名称设置 vec3 uniform。 */
XGE_API int xgeShaderUniform3f(xge_shader pShader, const char* sName, float fX, float fY, float fZ);
/* 按名称设置 vec4 uniform。 */
XGE_API int xgeShaderUniform4f(xge_shader pShader, const char* sName, float fX, float fY, float fZ, float fW);
/* 创建着色器变体集（按宏组合缓存编译产物）。 */
XGE_API int xgeShaderVariantSetInit(xge_shader_variant_set pSet, const char* sVertexSource, const char* sFragmentSource);
/* 释放变体集。 */
XGE_API void xgeShaderVariantSetFree(xge_shader_variant_set pSet);
/* 按宏定义组合取（或编译并缓存）变体着色器。 */
XGE_API int xgeShaderVariantGet(xge_shader_variant_set pSet, uint32_t iKey, const xge_shader_define_t* pDefines, int iDefineCount, xge_shader* ppShader);
/* 材质重置为默认（内置纹理着色器）。 */
#if XGE_ENABLE_2D
XGE_API void xgeMaterialInit(xge_material pMaterial);
/* Clear material slots, releasing their texture references and a shader
 * reference acquired by the checked setter. The legacy shader slot is borrowed. */
XGE_API void xgeMaterialFree(xge_material pMaterial);
/* 绑定借用的自定义着色器；调用方保证 shader 记录与程序在使用期间有效。 */
XGE_API void xgeMaterialSetShader(xge_material pMaterial, xge_shader pShader);
/* Retain a real shader reference. The legacy void setter remains borrowed. */
XGE_API int xgeMaterialSetShaderChecked(xge_material material,xge_shader shader);
/* 设置主纹理槽。 */
XGE_API void xgeMaterialSetTexture(xge_material pMaterial, xge_texture pTexture);
/* Checked retain-before-publish; failure preserves the prior texture slot. */
XGE_API int xgeMaterialSetTextureChecked(xge_material pMaterial, xge_texture pTexture);
/* 设置第二纹理槽。 */
XGE_API void xgeMaterialSetTexture2(xge_material pMaterial, xge_texture pTexture);
/* Checked retain-before-publish; failure preserves the prior texture slot. */
XGE_API int xgeMaterialSetTexture2Checked(xge_material pMaterial, xge_texture pTexture);
/* 设置第三纹理槽。 */
XGE_API void xgeMaterialSetTexture3(xge_material pMaterial, xge_texture pTexture);
/* Checked retain-before-publish; failure preserves the prior texture slot. */
XGE_API int xgeMaterialSetTexture3Checked(xge_material pMaterial, xge_texture pTexture);
/* 设置材质着色（乘色）。 */
XGE_API void xgeMaterialSetColor(xge_material pMaterial, uint32_t iColor);
/* 设置材质混合模式。 */
XGE_API void xgeMaterialSetBlend(xge_material pMaterial, int iBlend);
/* 以材质绘制一个纹理项。 */
XGE_API void xgeMaterialDraw(xge_material pMaterial, const xge_draw_t* pDraw);
/* 创建静态网格（顶点 + uint16 索引）。 */
XGE_API int xgeMeshCreate(xge_mesh pMesh, const xge_vertex_t* pVertices, int iVertexCount, const uint16_t* pIndices, int iIndexCount, uint32_t iFlags);
/* 更新网格顶点与索引数据。 */
XGE_API int xgeMeshUpdate(xge_mesh pMesh, const xge_vertex_t* pVertices, int iVertexCount, const uint16_t* pIndices, int iIndexCount);
/* 释放网格。 */
XGE_API void xgeMeshFree(xge_mesh pMesh);
/* 绘制网格；当前实现每次调用全量重传顶点（适合低频静态图）。 */
XGE_API void xgeMeshDraw(xge_mesh pMesh, xge_texture pTexture, uint32_t iFlags);
/* 立即绘制纹理于 (fX,fY)，保持原始尺寸。 */
XGE_API void xgeDraw(xge_texture pTexture, float fX, float fY);
/* 按完整绘制描述（缩放/旋转/混合/裁剪等）立即绘制纹理。 */
XGE_API void xgeDrawEx(const xge_draw_t* pDraw);
/* 绘制 2.5D 透视四边形，顶点含深度分量，由相机投影。 */
XGE_API void xgeDrawQuad3D(xge_texture pTexture, const xge_vertex_t* pVertices, uint32_t iFlags);
/* 像素对齐立即绘制纹理。 */
XGE_API void xgeDrawPx(xge_texture pTexture, int iX, int iY);
/* 以源区域初始化九宫格，切口取区域的三等分。 */
XGE_API void xgeNinePatchInitSimple(xge_nine_patch pPatch, xge_texture pTexture, xge_rect_t tSrc);
/* 以源区域和四条切口线初始化九宫格。 */
XGE_API void xgeNinePatchInit(xge_nine_patch pPatch, xge_texture pTexture, xge_rect_t tSrc, float fX1, float fY1, float fX2, float fY2);
/* 设置九宫格拉伸模式（拉伸/平铺）。 */
XGE_API void xgeNinePatchSetMode(xge_nine_patch pPatch, int iMode);
/* 设置九宫格着色（乘色）。 */
XGE_API void xgeNinePatchSetColor(xge_nine_patch pPatch, uint32_t iColor);
/* 绘制九宫格到目标矩形。 */
XGE_API void xgeNinePatchDraw(const xge_nine_patch_t* pPatch, xge_rect_t tDst, uint32_t iFlags);
/* Whole texture, no border, stretch, opaque white. */
XGE_API xge_nine_patch_style_t xgeNinePatchStyleDefault(void);
/* Creator thread. Zero source extent selects the texture extent. Finite
 * normalized cuts are clamped and sorted. Each submitted piece retains the
 * texture via the draw queue. On failure the already queued prefix remains. */
XGE_API int xgeTextureDrawNinePatch(xge_texture pTexture, const xge_nine_patch_style_t* pStyle, xge_rect_t tDst, uint32_t iFlags);
/* 创建精灵批（绑定纹理与容量）。 */
XGE_API int xgeSpriteBatchInit(xge_sprite_batch pBatch, xge_texture pTexture, int iCapacity, uint32_t iFlags);
/* 释放精灵批。 */
XGE_API void xgeSpriteBatchFree(xge_sprite_batch pBatch);
/* 清空批内容（保留容量）。 */
XGE_API void xgeSpriteBatchClear(xge_sprite_batch pBatch);
/* 追加一个绘制项（xge_draw_t 描述）。 */
XGE_API int xgeSpriteBatchAdd(xge_sprite_batch pBatch, const xge_draw_t* pDraw);
/* 提交绘制批内全部项。 */
XGE_API int xgeSpriteBatchFlush(xge_sprite_batch pBatch);
/* Retarget only an empty batch; retained vertex storage is reused. */
XGE_API int xgeSpriteBatchSetTexture(xge_sprite_batch pBatch, xge_texture pTexture);
/* NULL material selects the default shader. Custom material tint is uColor. */
XGE_API int xgeSpriteBatchFlushMaterial(xge_sprite_batch pBatch, const xge_material_t* pMaterial);
/* 绘制实心点；fSize 为直径，像素单位。 */
XGE_API void xgeShapePoint(float fX, float fY, float fSize, uint32_t iColor);
/* 绘制像素对齐实心点。 */
XGE_API void xgeShapePointPx(float fX, float fY, float fSize, uint32_t iColor);
/* 绘制线段；fWidth 为线宽。 */
XGE_API void xgeShapeLine(float fX0, float fY0, float fX1, float fY1, float fWidth, uint32_t iColor);
/* 绘制像素对齐线段。 */
XGE_API void xgeShapeLinePx(float fX0, float fY0, float fX1, float fY1, float fWidth, uint32_t iColor);
/* 绘制实心矩形。 */
XGE_API void xgeShapeRectFill(xge_rect_t tRect, uint32_t iColor);
/* 绘制像素对齐实心矩形。 */
XGE_API void xgeShapeRectFillPx(xge_rect_t tRect, uint32_t iColor);
/* 绘制矩形描边，线宽居中于边界。 */
XGE_API void xgeShapeRectStroke(xge_rect_t tRect, float fWidth, uint32_t iColor);
/* 绘制像素对齐矩形描边。 */
XGE_API void xgeShapeRectStrokePx(xge_rect_t tRect, float fWidth, uint32_t iColor);
/* 以整数像素坐标绘制实心矩形。 */
XGE_API void xgeShapeRectFillPixels(xge_rect_i_t tRect, uint32_t iColor);
/* 按四边各自宽度绘制矩形边框。 */
XGE_API void xgeShapeRectBorderPixels(xge_rect_i_t tRect, xge_edges_i_t tBorder, uint32_t iColor);
/* 以 (fX,fY) 为圆心绘制实心圆。 */
XGE_API void xgeShapeCircleFill(float fX, float fY, float fRadius, uint32_t iColor);
/* 绘制像素对齐实心圆。 */
XGE_API void xgeShapeCircleFillPx(float fX, float fY, float fRadius, uint32_t iColor);
/* 绘制圆描边。 */
XGE_API void xgeShapeCircleStroke(float fX, float fY, float fRadius, float fWidth, uint32_t iColor);
/* 绘制像素对齐圆描边。 */
XGE_API void xgeShapeCircleStrokePx(float fX, float fY, float fRadius, float fWidth, uint32_t iColor);
/* 绘制圆弧线段；角度为弧度，自 fStartRadians 到 fEndRadians。 */
XGE_API void xgeShapeArc(float fX, float fY, float fRadius, float fStartRadians, float fEndRadians, float fWidth, uint32_t iColor);
/* 绘制像素对齐圆弧线段。 */
XGE_API void xgeShapeArcPx(float fX, float fY, float fRadius, float fStartRadians, float fEndRadians, float fWidth, uint32_t iColor);
/* 绘制实心三角形。 */
XGE_API void xgeShapeTriangleFill(xge_vec2_t tA, xge_vec2_t tB, xge_vec2_t tC, uint32_t iColor);
/* 绘制像素对齐实心三角形。 */
XGE_API void xgeShapeTriangleFillPx(xge_vec2_t tA, xge_vec2_t tB, xge_vec2_t tC, uint32_t iColor);
/* 绘制三角形描边。 */
XGE_API void xgeShapeTriangleStroke(xge_vec2_t tA, xge_vec2_t tB, xge_vec2_t tC, float fWidth, uint32_t iColor);
/* 绘制像素对齐三角形描边。 */
XGE_API void xgeShapeTriangleStrokePx(xge_vec2_t tA, xge_vec2_t tB, xge_vec2_t tC, float fWidth, uint32_t iColor);
/* 以两轴半径绘制实心椭圆。 */
XGE_API void xgeShapeEllipseFill(float fX, float fY, float fRadiusX, float fRadiusY, uint32_t iColor);
/* 绘制像素对齐实心椭圆。 */
XGE_API void xgeShapeEllipseFillPx(float fX, float fY, float fRadiusX, float fRadiusY, uint32_t iColor);
/* 绘制椭圆描边。 */
XGE_API void xgeShapeEllipseStroke(float fX, float fY, float fRadiusX, float fRadiusY, float fWidth, uint32_t iColor);
/* 绘制像素对齐椭圆描边。 */
XGE_API void xgeShapeEllipseStrokePx(float fX, float fY, float fRadiusX, float fRadiusY, float fWidth, uint32_t iColor);
/* 绘制扇形填充；角度为弧度。 */
XGE_API void xgeShapePieFill(float fX, float fY, float fRadiusX, float fRadiusY, float fStartRadians, float fEndRadians, uint32_t iColor);
/* 绘制像素对齐扇形填充。 */
XGE_API void xgeShapePieFillPx(float fX, float fY, float fRadiusX, float fRadiusY, float fStartRadians, float fEndRadians, uint32_t iColor);
/* 绘制弓形（弦切）填充；角度为弧度。 */
XGE_API void xgeShapeChordFill(float fX, float fY, float fRadiusX, float fRadiusY, float fStartRadians, float fEndRadians, uint32_t iColor);
/* 绘制像素对齐弓形填充。 */
XGE_API void xgeShapeChordFillPx(float fX, float fY, float fRadiusX, float fRadiusY, float fStartRadians, float fEndRadians, uint32_t iColor);
/* 绘制胶囊形（矩形加半圆端）填充。 */
XGE_API void xgeShapeCapsuleFill(xge_rect_t tRect, uint32_t iColor);
/* 绘制像素对齐胶囊形填充。 */
XGE_API void xgeShapeCapsuleFillPx(xge_rect_t tRect, uint32_t iColor);
/* 绘制胶囊形描边。 */
XGE_API void xgeShapeCapsuleStroke(xge_rect_t tRect, float fWidth, uint32_t iColor);
/* 绘制像素对齐胶囊形描边。 */
XGE_API void xgeShapeCapsuleStrokePx(xge_rect_t tRect, float fWidth, uint32_t iColor);
/* 设置立即形状渲染模式（SDF 或网格抗锯齿）。 */
XGE_API void xgeShapeRenderModeSet(int iMode);
/* 读取立即形状渲染模式。 */
XGE_API int xgeShapeRenderModeGet(void);
/* 设置圆角矩形圆角模式。 */
XGE_API void xgeShapeRoundRectModeSet(int iMode);
/* 读取圆角矩形圆角模式。 */
XGE_API int xgeShapeRoundRectModeGet(void);
/* 绘制四角同半径实心圆角矩形。 */
XGE_API void xgeShapeRoundRectFill(xge_rect_t tRect, float fRadius, uint32_t iColor);
/* 绘制像素对齐实心圆角矩形。 */
XGE_API void xgeShapeRoundRectFillPx(xge_rect_t tRect, float fRadius, uint32_t iColor);
/* 绘制四角独立半径的实心圆角矩形。 */
XGE_API void xgeShapeRoundRectFillEx(xge_rect_t tRect, xge_shape_round_rect_t tRadii, int iMode, uint32_t iColor);
/* 绘制像素对齐、四角独立半径的实心圆角矩形。 */
XGE_API void xgeShapeRoundRectFillExPx(xge_rect_t tRect, xge_shape_round_rect_t tRadii, int iMode, uint32_t iColor);
/* 绘制四角同半径圆角矩形描边。 */
XGE_API void xgeShapeRoundRectStroke(xge_rect_t tRect, float fRadius, float fWidth, uint32_t iColor);
/* 绘制像素对齐圆角矩形描边。 */
XGE_API void xgeShapeRoundRectStrokePx(xge_rect_t tRect, float fRadius, float fWidth, uint32_t iColor);
/* 绘制四角独立半径的圆角矩形描边。 */
XGE_API void xgeShapeRoundRectStrokeEx(xge_rect_t tRect, xge_shape_round_rect_t tRadii, int iMode, float fWidth, uint32_t iColor);
/* 绘制像素对齐、四角独立半径的圆角矩形描边。 */
XGE_API void xgeShapeRoundRectStrokeExPx(xge_rect_t tRect, xge_shape_round_rect_t tRadii, int iMode, float fWidth, uint32_t iColor);
/* 一次绘制圆角矩形填充与描边。 */
XGE_API void xgeShapeRoundRectDraw(xge_rect_t tRect, float fRadius, uint32_t iFillColor, float fStrokeWidth, uint32_t iStrokeColor);
/* 像素对齐一次绘制圆角矩形填充与描边。 */
XGE_API void xgeShapeRoundRectDrawPx(xge_rect_t tRect, float fRadius, uint32_t iFillColor, float fStrokeWidth, uint32_t iStrokeColor);
/* 四角独立半径一次绘制圆角矩形填充与描边。 */
XGE_API void xgeShapeRoundRectDrawEx(xge_rect_t tRect, xge_shape_round_rect_t tRadii, int iMode, uint32_t iFillColor, float fStrokeWidth, uint32_t iStrokeColor);
/* 像素对齐、四角独立半径一次绘制填充与描边。 */
XGE_API void xgeShapeRoundRectDrawExPx(xge_rect_t tRect, xge_shape_round_rect_t tRadii, int iMode, uint32_t iFillColor, float fStrokeWidth, uint32_t iStrokeColor);
/* 绘制多边形填充。 */
XGE_API void xgeShapePolygonFill(const xge_vec2_t* pPoints, int iCount, uint32_t iColor);
/* 绘制像素对齐多边形填充。 */
XGE_API void xgeShapePolygonFillPx(const xge_vec2_t* pPoints, int iCount, uint32_t iColor);
/* 以顶点缓冲加索引列表绘制带色三角形网格。 */
XGE_API int xgeShapeMeshFill(const xge_shape_vertex_t* pVertices, int iVertexCount, const uint32_t* pIndices, int iIndexCount);
/* 绘制像素对齐三角形网格。 */
XGE_API int xgeShapeMeshFillPx(const xge_shape_vertex_t* pVertices, int iVertexCount, const uint32_t* pIndices, int iIndexCount);
#endif
/* 矩阵重置为单位阵。 */
#if XGE_ENABLE_SHAPE_EX
XGE_API int xgeShapeExMatrixIdentity(xge_shape_ex_matrix_t* pMatrix);
/* 矩阵复合：pOut = pParent * pLocal。 */
XGE_API int xgeShapeExMatrixMultiply(xge_shape_ex_matrix_t* pOut, const xge_shape_ex_matrix_t* pParent, const xge_shape_ex_matrix_t* pLocal);
/* 矩阵左乘平移。 */
XGE_API int xgeShapeExMatrixTranslate(xge_shape_ex_matrix_t* pMatrix, float fTX, float fTY);
/* 矩阵左乘缩放。 */
XGE_API int xgeShapeExMatrixScale(xge_shape_ex_matrix_t* pMatrix, float fSX, float fSY);
/* 矩阵左乘旋转（弧度）。 */
XGE_API int xgeShapeExMatrixRotate(xge_shape_ex_matrix_t* pMatrix, float fRadians);
/* 矩阵左乘斜切（X/Y 弧度）。 */
XGE_API int xgeShapeExMatrixSkew(xge_shape_ex_matrix_t* pMatrix, float fXRadians, float fYRadians);
/* 求逆矩阵；不可逆时返回错误。 */
XGE_API int xgeShapeExMatrixInvert(xge_shape_ex_matrix_t* pOut, const xge_shape_ex_matrix_t* pMatrix);
/* 以矩阵变换点（含平移）。 */
XGE_API int xgeShapeExMatrixPoint(xge_vec2_t* pOut, const xge_shape_ex_matrix_t* pMatrix, xge_vec2_t tPoint);
/* 以矩阵变换向量（不含平移）。 */
XGE_API int xgeShapeExMatrixVector(xge_vec2_t* pOut, const xge_shape_ex_matrix_t* pMatrix, xge_vec2_t tVector);
/* 变换矩形并输出轴对齐包围盒。 */
XGE_API int xgeShapeExMatrixRectBounds(xge_rect_t* pOut, const xge_shape_ex_matrix_t* pMatrix, xge_rect_t tRect);
/* 输出矩阵的平均缩放因子（non-scaling 描边用）。 */
XGE_API int xgeShapeExMatrixStrokeScale(float* pScale, const xge_shape_ex_matrix_t* pMatrix);
/* 创建空矢量路径对象。 */
XGE_API int xgeShapeExCreate(xge_shape_ex* ppShape);
/* 路径引用计数加一。 */
XGE_API int xgeShapeExAddRef(xge_shape_ex pShape);
/* Take an independent owning reference to the same shape on its owning
 * thread. The input must stay alive during the call. No geometry is copied.
 * *ppShared is cleared on failure. Release success with xgeShapeExDestroy. */
XGE_API int xgeShapeExShareOwned(xge_shape_ex pShape, xge_shape_ex* ppShared);
/* 读取路径引用计数。 */
XGE_API int xgeShapeExRefCountGet(xge_shape_ex pShape, int* pRefCount);
/* 由名称散列出形状 id（跨进程稳定）。 */
XGE_API uint32_t xgeShapeExIdFromName(const char* sName);
/* 设置形状 id。 */
XGE_API int xgeShapeExId(xge_shape_ex pShape, uint32_t iId);
/* 读取形状 id。 */
XGE_API int xgeShapeExIdGet(xge_shape_ex pShape, uint32_t* pId);
/* 取所属父场景；未挂载时输出 NULL。 */
XGE_API int xgeShapeExParentGet(xge_shape_ex pShape, xge_shape_ex_scene* ppParentScene);
/* 深拷贝路径（不含父级关系）。 */
XGE_API int xgeShapeExClone(xge_shape_ex pShape, xge_shape_ex* ppClone);
/* 路径引用计数减一，归零时释放。 */
XGE_API void xgeShapeExDestroy(xge_shape_ex pShape);
/* 清空路径与全部绘制属性。 */
XGE_API int xgeShapeExReset(xge_shape_ex pShape);
/* 移动当前点到指定位置，开始新子路径。 */
XGE_API int xgeShapeExMoveTo(xge_shape_ex pShape, float fX, float fY);
/* 从当前点连直线。 */
XGE_API int xgeShapeExLineTo(xge_shape_ex pShape, float fX, float fY);
/* 追加二次贝塞尔曲线。 */
XGE_API int xgeShapeExQuadTo(xge_shape_ex pShape, float fCX, float fCY, float fX, float fY);
/* 追加三次贝塞尔曲线。 */
XGE_API int xgeShapeExCubicTo(xge_shape_ex pShape, float fC1X, float fC1Y, float fC2X, float fC2Y, float fX, float fY);
/* 追加椭圆弧到指定终点（SVG arc 参数语义）。 */
XGE_API int xgeShapeExArcTo(xge_shape_ex pShape, float fRX, float fRY, float fAxisDegrees, int bLargeArc, int bSweep, float fX, float fY);
/* 闭合当前子路径。 */
XGE_API int xgeShapeExClose(xge_shape_ex pShape);
/* 以三角形顶点直接追加闭合子路径。 */
XGE_API int xgeShapeExAppendTriangle(xge_shape_ex pShape, float fX1, float fY1, float fX2, float fY2, float fX3, float fY3, int bClockwise);
/* 以线段两端点追加开放子路径。 */
XGE_API int xgeShapeExAppendLine(xge_shape_ex pShape, float fX1, float fY1, float fX2, float fY2);
/* 以点列追加折线子路径。 */
XGE_API int xgeShapeExAppendPolyline(xge_shape_ex pShape, const xge_vec2_t* pPoints, int iPointCount);
/* 以点列追加闭合多边形子路径。 */
XGE_API int xgeShapeExAppendPolygon(xge_shape_ex pShape, const xge_vec2_t* pPoints, int iPointCount);
/* 追加矩形子路径（可带圆角半径）。 */
XGE_API int xgeShapeExAppendRect(xge_shape_ex pShape, float fX, float fY, float fW, float fH, float fRX, float fRY, int bClockwise);
/* 追加胶囊形子路径。 */
XGE_API int xgeShapeExAppendCapsule(xge_shape_ex pShape, float fX, float fY, float fW, float fH, int bClockwise);
/* 追加圆形子路径（两轴半径可不同）。 */
XGE_API int xgeShapeExAppendCircle(xge_shape_ex pShape, float fCX, float fCY, float fRX, float fRY, int bClockwise);
/* 追加椭圆子路径。 */
XGE_API int xgeShapeExAppendEllipse(xge_shape_ex pShape, float fCX, float fCY, float fRX, float fRY, int bClockwise);
/* 追加圆弧开放子路径（起止弧度）。 */
XGE_API int xgeShapeExAppendArc(xge_shape_ex pShape, float fCX, float fCY, float fRX, float fRY, float fStartRadians, float fEndRadians);
/* 追加扇形闭合子路径。 */
XGE_API int xgeShapeExAppendPie(xge_shape_ex pShape, float fCX, float fCY, float fRX, float fRY, float fStartRadians, float fEndRadians);
/* 追加弓形闭合子路径。 */
XGE_API int xgeShapeExAppendChord(xge_shape_ex pShape, float fCX, float fCY, float fRX, float fRY, float fStartRadians, float fEndRadians);
/* 以命令流 + 点列批量追加路径。 */
XGE_API int xgeShapeExAppendPath(xge_shape_ex pShape, const uint8_t* pCommands, int iCommandCount, const xge_vec2_t* pPoints, int iPointCount);
/* 解析 SVG path data 字符串并追加。 */
XGE_API int xgeShapeExAppendSvgPath(xge_shape_ex pShape, const char* sPath);
/* 输出内部命令流与点列（只读视图）。 */
XGE_API int xgeShapeExGetPath(xge_shape_ex pShape, const uint8_t** ppCommands, int* pCommandCount, const xge_vec2_t** ppPoints, int* pPointCount);
/* 把路径序列化为 SVG path data；缓冲不足时输出所需大小。 */
XGE_API int xgeShapeExGetSvgPathData(xge_shape_ex pShape, char* sBuffer, int iBufferSize, int* pRequiredSize);

/* Return the exact serialized path length without allocating a text buffer.
 * The count excludes the terminating NUL. */
XGE_API int xgeShapeExGetSvgPathSize(xge_shape_ex pShape, size_t* pTextBytes);
/* Export locale-independent SVG path data. On success the independent XRT
 * allocation is NUL-terminated and the byte count excludes its terminator.
 * Release the result with xrtFree. Failure publishes NULL and zero. */
XGE_API int xgeShapeExExportSvgPathData(xge_shape_ex pShape, char** ppText, size_t* pTextBytes);
/* 设置纯色填充。 */
XGE_API int xgeShapeExFillColor(xge_shape_ex pShape, uint32_t iColor);
/* 读取填充类型（纯色/线性/径向）。 */
XGE_API int xgeShapeExFillTypeGet(xge_shape_ex pShape, int* pType);
/* 读取纯色填充色；非纯色填充时返回错误。 */
XGE_API int xgeShapeExFillColorGet(xge_shape_ex pShape, uint32_t* pColor);
/* 设置线性渐变填充；iUnits 选用户空间/对象包围盒。 */
XGE_API int xgeShapeExFillLinearGradient(xge_shape_ex pShape, float fX1, float fY1, float fX2, float fY2, int iUnits, const xge_shape_ex_color_stop_t* pStops, int iStopCount);
/* 输出线性渐变填充参数与色标视图。 */
XGE_API int xgeShapeExFillLinearGradientGet(xge_shape_ex pShape, float* pX1, float* pY1, float* pX2, float* pY2, int* pUnits, const xge_shape_ex_color_stop_t** ppStops, int* pStopCount);
/* 设置径向渐变填充（圆心/焦点半径版）。 */
XGE_API int xgeShapeExFillRadialGradient(xge_shape_ex pShape, float fCX, float fCY, float fRadius, float fFX, float fFY, int iUnits, const xge_shape_ex_color_stop_t* pStops, int iStopCount);
/* 设置径向渐变填充（含焦点半径扩展）。 */
XGE_API int xgeShapeExFillRadialGradientEx(xge_shape_ex pShape, float fCX, float fCY, float fRadius, float fFX, float fFY, float fFocalRadius, int iUnits, const xge_shape_ex_color_stop_t* pStops, int iStopCount);
/* 输出径向渐变参数。 */
XGE_API int xgeShapeExFillRadialGradientGet(xge_shape_ex pShape, float* pCX, float* pCY, float* pRadius, float* pFX, float* pFY, int* pUnits, const xge_shape_ex_color_stop_t** ppStops, int* pStopCount);
/* 输出径向渐变参数（含焦点半径）。 */
XGE_API int xgeShapeExFillRadialGradientGetEx(xge_shape_ex pShape, float* pCX, float* pCY, float* pRadius, float* pFX, float* pFY, float* pFocalRadius, int* pUnits, const xge_shape_ex_color_stop_t** ppStops, int* pStopCount);
/* 设置填充渐变扩散模式（Pad/Reflect/Repeat）。 */
XGE_API int xgeShapeExFillGradientSpread(xge_shape_ex pShape, int iSpread);
/* 读取填充渐变扩散模式。 */
XGE_API int xgeShapeExFillGradientSpreadGet(xge_shape_ex pShape, int* pSpread);
/* 设置填充渐变梯度空间的变换矩阵。 */
XGE_API int xgeShapeExFillGradientTransformSet(xge_shape_ex pShape, const xge_shape_ex_matrix_t* pMatrix);
/* 重置填充渐变变换。 */
XGE_API int xgeShapeExFillGradientTransformIdentity(xge_shape_ex pShape);
/* 读取填充渐变变换。 */
XGE_API int xgeShapeExFillGradientTransformGet(xge_shape_ex pShape, xge_shape_ex_matrix_t* pMatrix);
/* 设置纯色描边。 */
XGE_API int xgeShapeExStrokeColor(xge_shape_ex pShape, uint32_t iColor);
/* 读取描边类型（纯色/线性/径向）。 */
XGE_API int xgeShapeExStrokeTypeGet(xge_shape_ex pShape, int* pType);
/* 读取纯色描边色；非纯色时返回错误。 */
XGE_API int xgeShapeExStrokeColorGet(xge_shape_ex pShape, uint32_t* pColor);
/* 设置描边线性渐变。 */
XGE_API int xgeShapeExStrokeLinearGradient(xge_shape_ex pShape, float fX1, float fY1, float fX2, float fY2, int iUnits, const xge_shape_ex_color_stop_t* pStops, int iStopCount);
/* 输出描边线性渐变参数。 */
XGE_API int xgeShapeExStrokeLinearGradientGet(xge_shape_ex pShape, float* pX1, float* pY1, float* pX2, float* pY2, int* pUnits, const xge_shape_ex_color_stop_t** ppStops, int* pStopCount);
/* 设置描边径向渐变。 */
XGE_API int xgeShapeExStrokeRadialGradient(xge_shape_ex pShape, float fCX, float fCY, float fRadius, float fFX, float fFY, int iUnits, const xge_shape_ex_color_stop_t* pStops, int iStopCount);
/* 设置描边径向渐变（含焦点半径）。 */
XGE_API int xgeShapeExStrokeRadialGradientEx(xge_shape_ex pShape, float fCX, float fCY, float fRadius, float fFX, float fFY, float fFocalRadius, int iUnits, const xge_shape_ex_color_stop_t* pStops, int iStopCount);
/* 输出描边径向渐变参数。 */
XGE_API int xgeShapeExStrokeRadialGradientGet(xge_shape_ex pShape, float* pCX, float* pCY, float* pRadius, float* pFX, float* pFY, int* pUnits, const xge_shape_ex_color_stop_t** ppStops, int* pStopCount);
/* 输出描边径向渐变参数（含焦点半径）。 */
XGE_API int xgeShapeExStrokeRadialGradientGetEx(xge_shape_ex pShape, float* pCX, float* pCY, float* pRadius, float* pFX, float* pFY, float* pFocalRadius, int* pUnits, const xge_shape_ex_color_stop_t** ppStops, int* pStopCount);
/* 设置描边渐变扩散模式。 */
XGE_API int xgeShapeExStrokeGradientSpread(xge_shape_ex pShape, int iSpread);
/* 读取描边渐变扩散模式。 */
XGE_API int xgeShapeExStrokeGradientSpreadGet(xge_shape_ex pShape, int* pSpread);
/* 设置描边渐变梯度变换。 */
XGE_API int xgeShapeExStrokeGradientTransformSet(xge_shape_ex pShape, const xge_shape_ex_matrix_t* pMatrix);
/* 重置描边渐变变换。 */
XGE_API int xgeShapeExStrokeGradientTransformIdentity(xge_shape_ex pShape);
/* 读取描边渐变变换。 */
XGE_API int xgeShapeExStrokeGradientTransformGet(xge_shape_ex pShape, xge_shape_ex_matrix_t* pMatrix);
/* 设置描边宽度（宽度居中于路径）。 */
XGE_API int xgeShapeExStrokeWidth(xge_shape_ex pShape, float fWidth);
/* 读取描边宽度。 */
XGE_API int xgeShapeExStrokeWidthGet(xge_shape_ex pShape, float* pWidth);
/* 设置线帽（Butt/Round/Square）。 */
XGE_API int xgeShapeExStrokeCap(xge_shape_ex pShape, int iCap);
/* 读取线帽。 */
XGE_API int xgeShapeExStrokeCapGet(xge_shape_ex pShape, int* pCap);
/* 设置拐角连接（Miter/Round/Bevel）。 */
XGE_API int xgeShapeExStrokeJoin(xge_shape_ex pShape, int iJoin);
/* 读取拐角连接。 */
XGE_API int xgeShapeExStrokeJoinGet(xge_shape_ex pShape, int* pJoin);
/* 设置斜接比例上限。 */
XGE_API int xgeShapeExStrokeMiterLimit(xge_shape_ex pShape, float fLimit);
/* 读取斜接上限。 */
XGE_API int xgeShapeExStrokeMiterLimitGet(xge_shape_ex pShape, float* pLimit);
/* 开关 non-scaling 描边（缩放时保持像素线宽）。 */
XGE_API int xgeShapeExStrokeNonScaling(xge_shape_ex pShape, int bNonScaling);
/* 读取 non-scaling 开关。 */
XGE_API int xgeShapeExStrokeNonScalingGet(xge_shape_ex pShape, int* pNonScaling);
/* 设置虚线模式（长短交替）与相位偏移。 */
XGE_API int xgeShapeExStrokeDash(xge_shape_ex pShape, const float* pDashPattern, int iDashCount, float fDashOffset);
/* 输出虚线模式视图与偏移。 */
XGE_API int xgeShapeExStrokeDashGet(xge_shape_ex pShape, const float** ppDashPattern, int* pDashCount, float* pDashOffset);
/* CPU-only snapshots with independent storage. Capture follows the shape's
 * usual caller-serialization rule. Read and release on the capturing thread.
 * Returned arrays are immutable while a snapshot reference is held. */
typedef struct xge_shape_path_snapshot xge_shape_path_snapshot;
typedef struct xge_shape_gradient_snapshot xge_shape_gradient_snapshot;
typedef struct xge_shape_dash_snapshot xge_shape_dash_snapshot;

typedef struct xge_shape_gradient_info_t {
	int iType, iUnits, iSpread;
	float fX1, fY1, fX2, fY2;
	float fRadius, fFocalX, fFocalY, fFocalRadius;
	xge_shape_ex_matrix_t tTransform;
} xge_shape_gradient_info_t;

/* Copy the shape's command and point streams into an independent snapshot
 * with one reference, even for an empty path. Clears *ppOut on failure. */
XGE_API int xgeShapeExCapturePath(xge_shape_ex pShape, xge_shape_path_snapshot** ppOut);
/* Retain on the capturing thread; wrong thread or saturation returns
 * INVALID_STATE without incrementing. */
XGE_API int xgeShapePathSnapshotAddRef(xge_shape_path_snapshot* pSnapshot);
/* Drop one reference on the capturing thread and free on final release.
 * Wrong-thread release returns INVALID_STATE without consuming it. */
XGE_API int xgeShapePathSnapshotReleaseChecked(xge_shape_path_snapshot* pSnapshot);
/* Borrow immutable command bytes on the capturing thread while holding a
 * reference. Both outputs are required; empty or failed reads give NULL/0
 * when both outputs are present. */
XGE_API int xgeShapePathSnapshotCommands(const xge_shape_path_snapshot* pSnapshot, const uint8_t** ppData, size_t* pCount);
/* Borrow immutable path points on the capturing thread while holding a
 * reference. Both outputs are required; empty or failed reads give NULL/0
 * when both outputs are present. */
XGE_API int xgeShapePathSnapshotPoints(const xge_shape_path_snapshot* pSnapshot, const xge_vec2_t** ppData, size_t* pCount);
/* Return NOT_FOUND for solid paint. Stops retain the original source order
 * and offsets. For radial paint (fX1,fY1) is the center. */
XGE_API int xgeShapeExCaptureFillGradient(xge_shape_ex pShape, xge_shape_gradient_snapshot** ppOut);
/* Copy stroke gradient geometry, transform and original stops into a
 * snapshot with one reference. Solid paint returns NOT_FOUND. Clears
 * *ppOut on failure. */
XGE_API int xgeShapeExCaptureStrokeGradient(xge_shape_ex pShape, xge_shape_gradient_snapshot** ppOut);
/* Retain on the capturing thread; wrong thread or saturation returns
 * INVALID_STATE without incrementing. */
XGE_API int xgeShapeGradientSnapshotAddRef(xge_shape_gradient_snapshot* pSnapshot);
/* Drop one reference on the capturing thread and free on final release.
 * Wrong-thread release returns INVALID_STATE without consuming it. */
XGE_API int xgeShapeGradientSnapshotReleaseChecked(xge_shape_gradient_snapshot* pSnapshot);
/* Copy gradient metadata, not stops, on the capturing thread. Linear paint
 * has zero radial/focal fields. Leaves *pInfo unchanged on failure. */
XGE_API int xgeShapeGradientSnapshotInfo(const xge_shape_gradient_snapshot* pSnapshot, xge_shape_gradient_info_t* pInfo);
/* Borrow immutable stops in source order with original offsets on the
 * capturing thread while holding a reference. Both outputs are required;
 * empty or failed reads give NULL/0 when both outputs are present. */
XGE_API int xgeShapeGradientSnapshotStops(const xge_shape_gradient_snapshot* pSnapshot, const xge_shape_ex_color_stop_t** ppData, size_t* pCount);
/* A shape without a dash pattern yields an empty snapshot. */
XGE_API int xgeShapeExCaptureStrokeDash(xge_shape_ex pShape, xge_shape_dash_snapshot** ppOut);
/* Retain on the capturing thread; wrong thread or saturation returns
 * INVALID_STATE without incrementing. */
XGE_API int xgeShapeDashSnapshotAddRef(xge_shape_dash_snapshot* pSnapshot);
/* Drop one reference on the capturing thread and free on final release.
 * Wrong-thread release returns INVALID_STATE without consuming it. */
XGE_API int xgeShapeDashSnapshotReleaseChecked(xge_shape_dash_snapshot* pSnapshot);
/* Copy the captured dash offset on the capturing thread, or zero if the
 * source had no stroke state. Leaves *pOffset unchanged on failure. */
XGE_API int xgeShapeDashSnapshotOffset(const xge_shape_dash_snapshot* pSnapshot, float* pOffset);
/* Borrow immutable dash lengths on the capturing thread while holding a
 * reference. Both outputs are required; empty or failed reads give NULL/0
 * when both outputs are present. */
XGE_API int xgeShapeDashSnapshotPattern(const xge_shape_dash_snapshot* pSnapshot, const float** ppData, size_t* pCount);
/* 设置路径裁剪区间 [fBegin,fEnd]（路径动画）；bSimultaneous 双向同步。 */
XGE_API int xgeShapeExTrimPath(xge_shape_ex pShape, float fBegin, float fEnd, int bSimultaneous);
/* 输出路径裁剪区间与启用状态。 */
XGE_API int xgeShapeExTrimPathGet(xge_shape_ex pShape, float* pBegin, float* pEnd, int* pSimultaneous, int* pEnabled);
/* 取消路径裁剪。 */
XGE_API int xgeShapeExTrimClear(xge_shape_ex pShape);
/* 设置填充规则（NonZero/EvenOdd）。 */
XGE_API int xgeShapeExFillRule(xge_shape_ex pShape, int iRule);
/* 读取填充规则。 */
XGE_API int xgeShapeExFillRuleGet(xge_shape_ex pShape, int* pRule);
/* 设置绘制顺序（先描边或先填充）。 */
XGE_API int xgeShapeExPaintOrder(xge_shape_ex pShape, int bStrokeFirst);
/* 读取绘制顺序。 */
XGE_API int xgeShapeExPaintOrderGet(xge_shape_ex pShape, int* pStrokeFirst);
/* 设置整体不透明度 [0,1]。 */
XGE_API int xgeShapeExOpacity(xge_shape_ex pShape, float fOpacity);
/* 读取整体不透明度。 */
XGE_API int xgeShapeExOpacityGet(xge_shape_ex pShape, float* pOpacity);
/* 设置可见性。 */
XGE_API int xgeShapeExVisible(xge_shape_ex pShape, int bVisible);
/* 读取可见性。 */
XGE_API int xgeShapeExVisibleGet(xge_shape_ex pShape, int* pVisible);
/* 设置混合模式（ShapeEx 内部离屏合成支持全部 18 种）。 */
XGE_API int xgeShapeExBlend(xge_shape_ex pShape, int iBlend);
/* 恢复默认混合。 */
XGE_API int xgeShapeExBlendClear(xge_shape_ex pShape);
/* 输出混合模式与是否显式设置。 */
XGE_API int xgeShapeExBlendGet(xge_shape_ex pShape, int* pBlend, int* pBlendSet);
/* 以路径为遮罩；iMethod 选 Alpha/Luma。 */
XGE_API int xgeShapeExMaskShapeSet(xge_shape_ex pShape, xge_shape_ex pTarget, int iMethod);
/* 以场景为遮罩；iMethod 选 Alpha/Luma。 */
XGE_API int xgeShapeExMaskSceneSet(xge_shape_ex pShape, xge_shape_ex_scene pTarget, int iMethod);
/* 移除遮罩。 */
XGE_API int xgeShapeExMaskClear(xge_shape_ex pShape);
/* 输出当前遮罩（方法/目标类型/句柄）。 */
XGE_API int xgeShapeExMaskGet(xge_shape_ex pShape, int* pMethod, int* pTargetType, xge_shape_ex* ppTargetShape, xge_shape_ex_scene* ppTargetScene);
/* 以回调绘制源内容并与遮罩场景合成（高级自定义遮罩入口）。 */
/* Calls pSourceDraw synchronously inside a temporary pass; the matrix is
 * valid through that call. The mask retains its scene and excludes structural
 * mutation until compositing completes. Nested passes must finish in scope.
 * Unbalanced passes are ended before returning an error; raw C pass storage
 * must remain valid until the pass has ended. */
XGE_API int xgeShapeExMaskCompositeScene(xge_shape_ex_scene pMaskScene, int iMethod, int iOutputBlend, xge_rect_t tSourceBounds, xge_shape_ex_draw_proc pSourceDraw, void* pSourceUser, float fTolerance, const xge_shape_ex_matrix_t* pParentMatrix, int bScreenSpace);
/* 计算路径轴对齐包围盒（含容差细分）。 */
XGE_API int xgeShapeExGetBounds(xge_shape_ex pShape, float fTolerance, xge_rect_t* pBounds);
/* 计算路径经自身变换后的定向包围盒（4 顶点）。 */
XGE_API int xgeShapeExGetOBB(xge_shape_ex pShape, float fTolerance, xge_vec2_t* pPoints4);
/* 快速判断包围盒与矩形是否相交。 */
XGE_API int xgeShapeExBoundsIntersects(xge_shape_ex pShape, xge_rect_t tRect, float fTolerance, int* pIntersects);
/* 精确判断路径与矩形是否相交。 */
XGE_API int xgeShapeExIntersects(xge_shape_ex pShape, xge_rect_t tRect, float fTolerance, int* pIntersects);
/* 精确相交判断（叠加父级矩阵）。 */
XGE_API int xgeShapeExIntersectsEx(xge_shape_ex pShape, xge_rect_t tRect, float fTolerance, const xge_shape_ex_matrix_t* pParentMatrix, int* pIntersects);
/* 精确命中测试（按填充规则）。 */
XGE_API int xgeShapeExContainsPoint(xge_shape_ex pShape, float fX, float fY, float fTolerance, int* pContains);
/* 精确命中测试（叠加父级矩阵）。 */
XGE_API int xgeShapeExContainsPointEx(xge_shape_ex pShape, float fX, float fY, float fTolerance, const xge_shape_ex_matrix_t* pParentMatrix, int* pContains);
/* 计算路径总长度（含容差细分）。 */
XGE_API int xgeShapeExGetLength(xge_shape_ex pShape, float fTolerance, float* pLength);
/* 取路径上指定弧长处的点与切线。 */
XGE_API int xgeShapeExGetPointAtLength(xge_shape_ex pShape, float fDistance, float fTolerance, xge_vec2_t* pPoint, xge_vec2_t* pTangent);
/* 创建路径测量器（预计算弧长表，多次查询高效）。 */
XGE_API int xgeShapeExPathMeasureCreate(xge_shape_ex_path_measure* ppMeasure, xge_shape_ex pShape, const xge_shape_ex_matrix_t* pMatrix, float fTolerance);
/* 释放路径测量器。 */
XGE_API void xgeShapeExPathMeasureDestroy(xge_shape_ex_path_measure pMeasure);
/* 读取测量器路径总长。 */
XGE_API int xgeShapeExPathMeasureGetLength(xge_shape_ex_path_measure pMeasure, float* pLength);
/* 取指定弧长处的点与切线。 */
XGE_API int xgeShapeExPathMeasureGetPointAtLength(xge_shape_ex_path_measure pMeasure, float fDistance, xge_vec2_t* pPoint, xge_vec2_t* pTangent);
/* 设置路径级矩形裁剪。 */
XGE_API int xgeShapeExClipRectSet(xge_shape_ex pShape, xge_rect_t tRect);
/* 输出矩形裁剪与启用状态。 */
XGE_API int xgeShapeExClipRectGet(xge_shape_ex pShape, xge_rect_t* pRect, int* pEnabled);
/* 追加一个路径裁剪（模板位求交）。 */
XGE_API int xgeShapeExClipShapeAdd(xge_shape_ex pShape, xge_shape_ex pClipShape);
/* 追加路径裁剪并指定模板模式。 */
XGE_API int xgeShapeExClipShapeAddEx(xge_shape_ex pShape, xge_shape_ex pClipShape, int iMode);
/* 读取路径裁剪数量。 */
XGE_API int xgeShapeExClipShapeGetCount(xge_shape_ex pShape, int* pCount);
/* 按索引取路径裁剪。 */
XGE_API int xgeShapeExClipShapeGetAt(xge_shape_ex pShape, int iIndex, xge_shape_ex* ppClipShape);
/* 按索引取路径裁剪及模式。 */
XGE_API int xgeShapeExClipShapeGetAtEx(xge_shape_ex pShape, int iIndex, xge_shape_ex* ppClipShape, int* pMode);
/* 清空全部路径裁剪。 */
XGE_API int xgeShapeExClipShapeClear(xge_shape_ex pShape);
/* 清空全部裁剪（含矩形）。 */
XGE_API int xgeShapeExClipClear(xge_shape_ex pShape);
/* 以模板缓冲裁剪开始（成对使用 StencilClipEnd）。 */
XGE_API int xgeShapeExStencilClipBegin(xge_shape_ex pClipShape, float fTolerance, const xge_shape_ex_matrix_t* pParentMatrix, int* pApplied);
/* 像素对齐的模板裁剪开始。 */
XGE_API int xgeShapeExStencilClipBeginPx(xge_shape_ex pClipShape, float fTolerance, const xge_shape_ex_matrix_t* pParentMatrix, int* pApplied);
/* 结束模板裁剪并恢复模板状态（与 Begin 成对）。 */
XGE_API int xgeShapeExStencilClipEnd(int bApplied, int iRet);
/* 以矩阵覆盖路径变换。 */
XGE_API int xgeShapeExTransformSet(xge_shape_ex pShape, const xge_shape_ex_matrix_t* pMatrix);
/* 重置路径变换。 */
XGE_API int xgeShapeExTransformIdentity(xge_shape_ex pShape);
/* 读取路径变换。 */
XGE_API int xgeShapeExTransformGet(xge_shape_ex pShape, xge_shape_ex_matrix_t* pMatrix);
/* 路径变换追加平移。 */
XGE_API int xgeShapeExTransformTranslate(xge_shape_ex pShape, float fTX, float fTY);
/* 路径变换追加缩放。 */
XGE_API int xgeShapeExTransformScale(xge_shape_ex pShape, float fSX, float fSY);
/* 路径变换追加旋转（弧度）。 */
XGE_API int xgeShapeExTransformRotate(xge_shape_ex pShape, float fRadians);
/* 路径变换追加斜切。 */
XGE_API int xgeShapeExTransformSkew(xge_shape_ex pShape, float fXRadians, float fYRadians);
/* 绘制路径（按 paint-order 应用填充与描边）。 */
XGE_API int xgeShapeExDraw(xge_shape_ex pShape, float fTolerance);
/* 像素对齐绘制路径。 */
XGE_API int xgeShapeExDrawPx(xge_shape_ex pShape, float fTolerance);
/* 绘制路径（叠加父级矩阵与父级不透明度）。 */
XGE_API int xgeShapeExDrawEx(xge_shape_ex pShape, float fTolerance, const xge_shape_ex_matrix_t* pParentMatrix, float fParentOpacity);
/* 像素对齐绘制（叠加父级矩阵与透明度）。 */
XGE_API int xgeShapeExDrawPxEx(xge_shape_ex pShape, float fTolerance, const xge_shape_ex_matrix_t* pParentMatrix, float fParentOpacity);
/* 创建空场景（形状容器节点）。 */
XGE_API int xgeShapeExSceneCreate(xge_shape_ex_scene* ppScene);
/* 场景引用计数加一。 */
XGE_API int xgeShapeExSceneAddRef(xge_shape_ex_scene pScene);
/* Take an independent owning reference to the same scene on its owning
 * thread. The input must stay alive during the call. No children are copied.
 * *ppShared is cleared on failure. Release success with xgeShapeExSceneDestroy. */
XGE_API int xgeShapeExSceneShareOwned(xge_shape_ex_scene pScene, xge_shape_ex_scene* ppShared);
/* 读取场景引用计数。 */
XGE_API int xgeShapeExSceneRefCountGet(xge_shape_ex_scene pScene, int* pRefCount);
/* 设置场景 id。 */
XGE_API int xgeShapeExSceneId(xge_shape_ex_scene pScene, uint32_t iId);
/* 读取场景 id。 */
XGE_API int xgeShapeExSceneIdGet(xge_shape_ex_scene pScene, uint32_t* pId);
/* 取父场景；无父时输出 NULL。 */
XGE_API int xgeShapeExSceneParentGet(xge_shape_ex_scene pScene, xge_shape_ex_scene* ppParentScene);
/* 深拷贝场景树。 */
XGE_API int xgeShapeExSceneClone(xge_shape_ex_scene pScene, xge_shape_ex_scene* ppClone);
/* 场景引用计数减一，归零时释放。 */
XGE_API void xgeShapeExSceneDestroy(xge_shape_ex_scene pScene);
/* 清空场景子节点（不销毁子对象本身）。 */
XGE_API int xgeShapeExSceneClear(xge_shape_ex_scene pScene);
/* 追加子路径到场景。 */
XGE_API int xgeShapeExSceneAdd(xge_shape_ex_scene pScene, xge_shape_ex pShape);
/* 追加子场景（形成场景树）。 */
XGE_API int xgeShapeExSceneAddScene(xge_shape_ex_scene pScene, xge_shape_ex_scene pChildScene);
/* 在指定子节点前插入路径。 */
XGE_API int xgeShapeExSceneInsert(xge_shape_ex_scene pScene, xge_shape_ex pShape, xge_shape_ex pBefore);
/* 按索引插入路径。 */
XGE_API int xgeShapeExSceneInsertShapeAt(xge_shape_ex_scene pScene, xge_shape_ex pShape, int iIndex);
/* 按索引插入子场景。 */
XGE_API int xgeShapeExSceneInsertSceneAt(xge_shape_ex_scene pScene, xge_shape_ex_scene pChildScene, int iIndex);
/* 从场景移除子路径（不销毁）。 */
XGE_API int xgeShapeExSceneRemove(xge_shape_ex_scene pScene, xge_shape_ex pShape);
/* 从场景移除子场景（不销毁）。 */
XGE_API int xgeShapeExSceneRemoveScene(xge_shape_ex_scene pScene, xge_shape_ex_scene pChildScene);
/* 读取直接子节点数量。 */
XGE_API int xgeShapeExSceneGetCount(xge_shape_ex_scene pScene, int* pCount);
/* 按索引取子路径。 */
XGE_API int xgeShapeExSceneGetAt(xge_shape_ex_scene pScene, int iIndex, xge_shape_ex* ppShape);
/* 按索引取子节点（含类型判别，路径或子场景）。 */
XGE_API int xgeShapeExSceneChildGetAt(xge_shape_ex_scene pScene, int iIndex, xge_shape_ex_scene_child_t* pChild);
/* Preorder traversal of the scene and its descendants. A zero visitor
 * result stops successfully. Child-list writes under the traversed root
 * return XGE_ERROR_BUSY until the last traversal returns; reads and nested
 * visits remain available. The callback's child record is borrowed. */
XGE_API int xgeShapeExSceneTraverse(xge_shape_ex_scene pScene, xge_shape_ex_scene_visit_proc onPaint, void* pUser);
/* 以矩阵覆盖场景变换（作用于全部子节点）。 */
XGE_API int xgeShapeExSceneTransformSet(xge_shape_ex_scene pScene, const xge_shape_ex_matrix_t* pMatrix);
/* 重置场景变换。 */
XGE_API int xgeShapeExSceneTransformIdentity(xge_shape_ex_scene pScene);
/* 读取场景变换。 */
XGE_API int xgeShapeExSceneTransformGet(xge_shape_ex_scene pScene, xge_shape_ex_matrix_t* pMatrix);
/* 场景变换追加平移。 */
XGE_API int xgeShapeExSceneTransformTranslate(xge_shape_ex_scene pScene, float fTX, float fTY);
/* 场景变换追加缩放。 */
XGE_API int xgeShapeExSceneTransformScale(xge_shape_ex_scene pScene, float fSX, float fSY);
/* 场景变换追加旋转（弧度）。 */
XGE_API int xgeShapeExSceneTransformRotate(xge_shape_ex_scene pScene, float fRadians);
/* 场景变换追加斜切。 */
XGE_API int xgeShapeExSceneTransformSkew(xge_shape_ex_scene pScene, float fXRadians, float fYRadians);
/* 设置场景整体不透明度。 */
XGE_API int xgeShapeExSceneOpacity(xge_shape_ex_scene pScene, float fOpacity);
/* 读取场景不透明度。 */
XGE_API int xgeShapeExSceneOpacityGet(xge_shape_ex_scene pScene, float* pOpacity);
/* 设置场景可见性。 */
XGE_API int xgeShapeExSceneVisible(xge_shape_ex_scene pScene, int bVisible);
/* 读取场景可见性。 */
XGE_API int xgeShapeExSceneVisibleGet(xge_shape_ex_scene pScene, int* pVisible);
/* 设置场景混合模式（离屏合成整棵子树）。 */
XGE_API int xgeShapeExSceneBlend(xge_shape_ex_scene pScene, int iBlend);
/* 恢复场景默认混合。 */
XGE_API int xgeShapeExSceneBlendClear(xge_shape_ex_scene pScene);
/* 输出场景混合模式与是否显式设置。 */
XGE_API int xgeShapeExSceneBlendGet(xge_shape_ex_scene pScene, int* pBlend, int* pBlendSet);
/* 场景级以路径为遮罩。 */
XGE_API int xgeShapeExSceneMaskShapeSet(xge_shape_ex_scene pScene, xge_shape_ex pTarget, int iMethod);
/* 场景级以场景为遮罩。 */
XGE_API int xgeShapeExSceneMaskSceneSet(xge_shape_ex_scene pScene, xge_shape_ex_scene pTarget, int iMethod);
/* 移除场景遮罩。 */
XGE_API int xgeShapeExSceneMaskClear(xge_shape_ex_scene pScene);
/* 输出场景遮罩（方法/目标类型/句柄）。 */
XGE_API int xgeShapeExSceneMaskGet(xge_shape_ex_scene pScene, int* pMethod, int* pTargetType, xge_shape_ex* ppTargetShape, xge_shape_ex_scene* ppTargetScene);
/* 场景级矩形裁剪。 */
XGE_API int xgeShapeExSceneClipRectSet(xge_shape_ex_scene pScene, xge_rect_t tRect);
/* 输出场景矩形裁剪与启用状态。 */
XGE_API int xgeShapeExSceneClipRectGet(xge_shape_ex_scene pScene, xge_rect_t* pRect, int* pEnabled);
/* 场景级追加路径裁剪。 */
XGE_API int xgeShapeExSceneClipShapeAdd(xge_shape_ex_scene pScene, xge_shape_ex pClipShape);
/* 场景级追加路径裁剪并指定模板模式。 */
XGE_API int xgeShapeExSceneClipShapeAddEx(xge_shape_ex_scene pScene, xge_shape_ex pClipShape, int iMode);
/* 读取场景路径裁剪数量。 */
XGE_API int xgeShapeExSceneClipShapeGetCount(xge_shape_ex_scene pScene, int* pCount);
/* 按索引取场景路径裁剪。 */
XGE_API int xgeShapeExSceneClipShapeGetAt(xge_shape_ex_scene pScene, int iIndex, xge_shape_ex* ppClipShape);
/* 按索引取场景路径裁剪及模式。 */
XGE_API int xgeShapeExSceneClipShapeGetAtEx(xge_shape_ex_scene pScene, int iIndex, xge_shape_ex* ppClipShape, int* pMode);
/* 清空场景路径裁剪。 */
XGE_API int xgeShapeExSceneClipShapeClear(xge_shape_ex_scene pScene);
/* 清空场景全部裁剪。 */
XGE_API int xgeShapeExSceneClipClear(xge_shape_ex_scene pScene);
/* 清空场景级滤镜特效。 */
XGE_API int xgeShapeExSceneEffectClear(xge_shape_ex_scene pScene);
/* 场景高斯模糊（sigma/方向/边框策略/质量档）。 */
XGE_API int xgeShapeExSceneEffectGaussianBlur(xge_shape_ex_scene pScene, float fSigma, int iDirection, int iBorder, int iQuality);
/* 场景投影（颜色/角度/距离/模糊）。 */
XGE_API int xgeShapeExSceneEffectDropShadow(xge_shape_ex_scene pScene, uint32_t iColor, float fAngleDegrees, float fDistance, float fSigma, int iQuality);
/* 以颜色填充场景 alpha 区域。 */
XGE_API int xgeShapeExSceneEffectFill(xge_shape_ex_scene pScene, uint32_t iColor);
/* 双色映射调色（黑/白端点 + 强度）。 */
XGE_API int xgeShapeExSceneEffectTint(xge_shape_ex_scene pScene, uint32_t iBlackColor, uint32_t iWhiteColor, float fIntensity);
/* 三色调映射（阴影/中间/高光）。 */
XGE_API int xgeShapeExSceneEffectTritone(xge_shape_ex_scene pScene, uint32_t iShadowColor, uint32_t iMidtoneColor, uint32_t iHighlightColor, int iBlend);
/* 读取场景特效数量。 */
XGE_API int xgeShapeExSceneEffectGetCount(xge_shape_ex_scene pScene, int* pCount);
/* 按索引输出特效描述。 */
XGE_API int xgeShapeExSceneEffectGetAt(xge_shape_ex_scene pScene, int iIndex, xge_shape_ex_scene_effect_t* pEffect);
/* 计算场景内容包围盒。 */
XGE_API int xgeShapeExSceneGetBounds(xge_shape_ex_scene pScene, float fTolerance, xge_rect_t* pBounds);
/* 计算场景定向包围盒（4 顶点）。 */
XGE_API int xgeShapeExSceneGetOBB(xge_shape_ex_scene pScene, float fTolerance, xge_vec2_t* pPoints4);
/* 快速判断场景包围盒与矩形相交。 */
XGE_API int xgeShapeExSceneBoundsIntersects(xge_shape_ex_scene pScene, xge_rect_t tRect, float fTolerance, int* pIntersects);
/* 精确判断场景内容与矩形相交。 */
XGE_API int xgeShapeExSceneIntersects(xge_shape_ex_scene pScene, xge_rect_t tRect, float fTolerance, int* pIntersects);
/* 精确相交判断（叠加父级矩阵）。 */
XGE_API int xgeShapeExSceneIntersectsEx(xge_shape_ex_scene pScene, xge_rect_t tRect, float fTolerance, const xge_shape_ex_matrix_t* pParentMatrix, int* pIntersects);
/* 场景内容命中测试。 */
XGE_API int xgeShapeExSceneContainsPoint(xge_shape_ex_scene pScene, float fX, float fY, float fTolerance, int* pContains);
/* 场景命中测试（叠加父级矩阵）。 */
XGE_API int xgeShapeExSceneContainsPointEx(xge_shape_ex_scene pScene, float fX, float fY, float fTolerance, const xge_shape_ex_matrix_t* pParentMatrix, int* pContains);
/* 命中测试并输出命中的子路径；未命中返回错误。 */
XGE_API int xgeShapeExSceneHitTest(xge_shape_ex_scene pScene, float fX, float fY, float fTolerance, xge_shape_ex* ppShape);
/* 命中测试（叠加父级矩阵）。 */
XGE_API int xgeShapeExSceneHitTestEx(xge_shape_ex_scene pScene, float fX, float fY, float fTolerance, const xge_shape_ex_matrix_t* pParentMatrix, xge_shape_ex* ppShape);
/* 绘制整棵场景树。 */
XGE_API int xgeShapeExSceneDraw(xge_shape_ex_scene pScene, float fTolerance);
/* 像素对齐绘制场景树。 */
XGE_API int xgeShapeExSceneDrawPx(xge_shape_ex_scene pScene, float fTolerance);
/* 绘制场景树（叠加父级矩阵与透明度）。 */
XGE_API int xgeShapeExSceneDrawEx(xge_shape_ex_scene pScene, float fTolerance, const xge_shape_ex_matrix_t* pParentMatrix, float fParentOpacity);
/* 像素对齐绘制（叠加父级矩阵与透明度）。 */
XGE_API int xgeShapeExSceneDrawPxEx(xge_shape_ex_scene pScene, float fTolerance, const xge_shape_ex_matrix_t* pParentMatrix, float fParentOpacity);
#endif
/* 创建空 SVG 文档；*ppSvg 输出句柄，失败时不被触碰。 */
#if XGE_ENABLE_SVG
XGE_API int xgeSvgCreate(xge_svg* ppSvg);
/* 释放文档引用；计数归零时销毁，此后句柄无效。 */
XGE_API void xgeSvgDestroy(xge_svg pSvg);
/* 清空文档内容（保留句柄）。 */
XGE_API int xgeSvgClear(xge_svg pSvg);
/* 深拷贝文档；*ppClone 为独立新句柄（引用计数 1）。 */
XGE_API int xgeSvgClone(xge_svg pSvg, xge_svg* ppClone);
/* 从 URI 解析并替换文档内容；sURI 走资源 provider（支持 res:// 打包路径）。 */
XGE_API int xgeSvgLoad(xge_svg pSvg, const char* sURI);
/* 按 URI 全局缓存加载：命中返回共享引用，未命中加载后入缓存。 */
XGE_API int xgeSvgLoadCached(const char* sURI, xge_svg* ppSvg);
/* 从内存缓冲解析 SVG 文本，语义同 xgeSvgLoad。 */
XGE_API int xgeSvgLoadMemory(xge_svg pSvg, const void* pData, int iSize);
/* 引用计数加一。 */
XGE_API int xgeSvgAddRef(xge_svg pSvg);
/* Acquire an independent reference to the same mutable document. */
XGE_API int xgeSvgShareOwned(xge_svg pSvg, xge_svg* ppShared);
/* 读取当前引用计数。 */
XGE_API int xgeSvgRefCountGet(xge_svg pSvg, int* pRefCount);
/* 使指定 URI 的缓存条目失效（下次重新加载）；条目不存在返回 XGE_ERROR_NOT_FOUND。 */
XGE_API int xgeSvgCacheInvalidate(const char* sURI);
/* 清空全部 SVG 文档缓存。 */
XGE_API void xgeSvgCacheClear(void);
/* Explicit caller-serialized cache. Entries share mutable documents within
 * this cache only; independent caches do not share document identity.
 * Load transfers one independent document reference to the caller. Remove,
 * Reset and Destroy drop cache references; existing document owners survive.
 * Resource/invalidation callbacks may release the external cache owner. Active
 * operations pin it through return and reject recursive Load/Remove/Reset. */
XGE_API int xgeSvgCacheCreate(xge_svg_cache* ppCache);
/* Release the external cache owner once; NULL is a no-op. If called during
 * a cache operation, final cleanup waits for its internal reference. Caller
 * document references remain valid after the cache is destroyed. */
XGE_API void xgeSvgCacheDestroy(xge_svg_cache pCache);
/* Look up the exact URI string, loading on a miss. Returns a reference to
 * the same mutable document on a hit; release it with xgeSvgDestroy. Leaves
 * *ppSvg unchanged on failure, including BUSY on recursive access. */
XGE_API int xgeSvgCacheLoad(xge_svg_cache pCache, const char* sURI, xge_svg* ppSvg);
/* Drop the cache's reference for the exact URI string. Returns NOT_FOUND
 * for a missing key or BUSY during another operation on this cache. */
XGE_API int xgeSvgCacheRemove(xge_svg_cache pCache, const char* sURI);
/* Drop all cached references without destroying the cache, including when
 * already empty. Returns BUSY during another operation on this cache. */
XGE_API int xgeSvgCacheReset(xge_svg_cache pCache);
/* 覆盖文档渲染尺寸（用户单位）。 */
XGE_API int xgeSvgSetSize(xge_svg pSvg, float fWidth, float fHeight);
/* 读取文档渲染尺寸；尚未设置时返回 XGE_ERROR_INVALID_STATE。 */
XGE_API int xgeSvgGetSize(xge_svg pSvg, float* pWidth, float* pHeight);
/* 设置渲染原点偏移。 */
XGE_API int xgeSvgSetOrigin(xge_svg pSvg, float fX, float fY);
/* 读取渲染原点。 */
XGE_API int xgeSvgGetOrigin(xge_svg pSvg, float* pX, float* pY);
/* 输出根元素 viewBox；文档未声明时不修改 pViewBox。 */
XGE_API int xgeSvgGetViewBox(xge_svg pSvg, xge_rect_t* pViewBox);
/* 按 id 查找文档节点；无匹配返回 XGE_ERROR_NOT_FOUND。 */
XGE_API int xgeSvgPaintGetById(xge_svg pSvg, uint32_t iId, xge_svg_paint* ppPaint);
/* 按名称查找文档节点（首个匹配）。 */
XGE_API int xgeSvgPaintGetByName(xge_svg pSvg, const char* sName, xge_svg_paint* ppPaint);
/* 获取文档根节点。 */
XGE_API int xgeSvgPaintGetPicture(xge_svg pSvg, xge_svg_paint* ppPaint);
/* Observe the current content generation. Loading/clearing returns Busy;
 * already attached links are rejected without disturbing their registration. */
XGE_API int xgeSvgPaintLifetimeWatch(xge_svg_paint pPaint, xge_svg_paint_watch_t* pLink,
	xge_svg_paint_invalidate_proc onInvalidate, void* pUser);
/* O(1), allocation-free and idempotent for detached zero-initialized links. */
XGE_API void xgeSvgPaintLifetimeUnwatch(xge_svg_paint_watch_t* pLink);
/* 读取节点数值 id。 */
XGE_API int xgeSvgPaintIdGet(xge_svg_paint pPaint, uint32_t* pId);
/* 读取节点名称；未命名返回 XGE_ERROR_NOT_FOUND。 */
XGE_API int xgeSvgPaintNameGet(xge_svg_paint pPaint, const char** ppName);
/* 读取节点元素类型编码（标签种类）。 */
XGE_API int xgeSvgPaintTypeGet(xge_svg_paint pPaint, int* pType);
/* 以矩阵整体覆盖节点变换。 */
XGE_API int xgeSvgPaintTransformSet(xge_svg_paint pPaint, const xge_shape_ex_matrix_t* pMatrix);
/* 重置节点变换为单位矩阵。 */
XGE_API int xgeSvgPaintTransformIdentity(xge_svg_paint pPaint);
/* 读取节点当前累计变换矩阵。 */
XGE_API int xgeSvgPaintTransformGet(xge_svg_paint pPaint, xge_shape_ex_matrix_t* pMatrix);
/* 在当前变换上追加平移。 */
XGE_API int xgeSvgPaintTransformTranslate(xge_svg_paint pPaint, float fTX, float fTY);
/* 在当前变换上追加缩放。 */
XGE_API int xgeSvgPaintTransformScale(xge_svg_paint pPaint, float fSX, float fSY);
/* 在当前变换上追加旋转，角度为弧度。 */
XGE_API int xgeSvgPaintTransformRotate(xge_svg_paint pPaint, float fRadians);
/* 设置节点不透明度，范围 [0,1]。 */
XGE_API int xgeSvgPaintOpacitySet(xge_svg_paint pPaint, float fOpacity);
/* 读取节点不透明度。 */
XGE_API int xgeSvgPaintOpacityGet(xge_svg_paint pPaint, float* pOpacity);
/* 设置节点可见性（0 隐藏）。 */
XGE_API int xgeSvgPaintVisibleSet(xge_svg_paint pPaint, int bVisible);
/* 读取节点可见性。 */
XGE_API int xgeSvgPaintVisibleGet(xge_svg_paint pPaint, int* pVisible);
/* 设置节点混合模式（ShapeEx 合成模式编码）。 */
XGE_API int xgeSvgPaintBlendSet(xge_svg_paint pPaint, int iBlend);
/* 读取节点混合模式。 */
XGE_API int xgeSvgPaintBlendGet(xge_svg_paint pPaint, int* pBlend);
/* 以 ShapeEx 形状作为节点遮罩；iMethod 指定 Alpha/Luma。 */
XGE_API int xgeSvgPaintMaskShapeSet(xge_svg_paint pPaint, xge_shape_ex pTarget, int iMethod);
/* 以 ShapeEx 场景作为节点遮罩；iMethod 指定 Alpha/Luma。 */
XGE_API int xgeSvgPaintMaskSceneSet(xge_svg_paint pPaint, xge_shape_ex_scene pTarget, int iMethod);
/* 移除节点遮罩。 */
XGE_API int xgeSvgPaintMaskClear(xge_svg_paint pPaint);
/* 读取当前遮罩：方法、目标类型及形状/场景句柄。 */
XGE_API int xgeSvgPaintMaskGet(xge_svg_paint pPaint, int* pMethod, int* pTargetType, xge_shape_ex* ppTargetShape, xge_shape_ex_scene* ppTargetScene);
/* 追加一个 ShapeEx 形状作为节点裁剪。 */
XGE_API int xgeSvgPaintClipShapeSet(xge_svg_paint pPaint, xge_shape_ex pClipShape);
/* 清空节点裁剪。 */
XGE_API int xgeSvgPaintClipClear(xge_svg_paint pPaint);
/* 输出裁剪包络矩形与启用状态。 */
XGE_API int xgeSvgPaintClipRectGet(xge_svg_paint pPaint, xge_rect_t* pRect, int* pEnabled);
/* 读取裁剪形状数量。 */
XGE_API int xgeSvgPaintClipShapeGetCount(xge_svg_paint pPaint, int* pCount);
/* 按索引取裁剪形状；越界返回 XGE_ERROR_NOT_FOUND。 */
XGE_API int xgeSvgPaintClipShapeGetAt(xge_svg_paint pPaint, int iIndex, xge_shape_ex* ppClipShape);
/* 按索引取裁剪形状及其裁剪模式。 */
XGE_API int xgeSvgPaintClipShapeGetAtEx(xge_svg_paint pPaint, int iIndex, xge_shape_ex* ppClipShape, int* pMode);
/* 取节点绑定的 ShapeEx 图形；非图形类节点返回 XGE_ERROR_NOT_FOUND。 */
XGE_API int xgeSvgPaintShapeGet(xge_svg_paint pPaint, xge_shape_ex* ppShape);
/* 取节点所属文档。 */
XGE_API int xgeSvgPaintOwnerGet(xge_svg_paint pPaint, xge_svg* ppSvg);
/* 取父节点；根节点时输出 NULL。 */
XGE_API int xgeSvgPaintParentGet(xge_svg_paint pPaint, xge_svg_paint* ppParent);
/* 读取直接子节点数量。 */
XGE_API int xgeSvgPaintChildGetCount(xge_svg_paint pPaint, int* pCount);
/* 按索引取子节点；越界返回 XGE_ERROR_NOT_FOUND。 */
XGE_API int xgeSvgPaintChildGetAt(xge_svg_paint pPaint, int iIndex, xge_svg_paint* ppChild);
/* 深度优先遍历子树并回调每个节点（含自身）。 */
XGE_API int xgeSvgPaintTraverse(xge_svg_paint pPaint, xge_svg_paint_visit_proc onPaint, void* pUser);
/* 计算节点局部包围盒；fTolerance 为曲线细分容差。 */
XGE_API int xgeSvgPaintGetBounds(xge_svg_paint pPaint, float fTolerance, xge_rect_t* pBounds);
/* 计算节点经自身变换后的定向包围盒，输出 4 顶点。 */
XGE_API int xgeSvgPaintGetOBB(xge_svg_paint pPaint, float fTolerance, xge_vec2_t* pPoints4);
/* 判断节点与矩形是否相交（含容差）。 */
XGE_API int xgeSvgPaintIntersects(xge_svg_paint pPaint, xge_rect_t tRect, float fTolerance, int* pIntersects);
/* 设置 preserveAspectRatio 策略字符串（如 "xMidYMid meet"）。 */
XGE_API int xgeSvgSetPreserveAspectRatio(xge_svg pSvg, const char* sValue);
/* 输出 preserveAspectRatio 解析结果（水平/垂直对齐与 meet/slice）。 */
XGE_API int xgeSvgGetPreserveAspectRatio(xge_svg pSvg, int* pAlignX, int* pAlignY, int* pMeetOrSlice);
/* 计算绘制到 tDst 时经 viewBox 与纵横比适配后的实际视口。 */
XGE_API int xgeSvgGetDrawViewport(xge_svg pSvg, xge_rect_t tDst, xge_rect_t* pViewport);
/* 计算文档内容包围盒（用户坐标）。 */
XGE_API int xgeSvgGetBounds(xge_svg pSvg, float fTolerance, xge_rect_t* pBounds);
/* 计算绘制到 tDst 后的屏幕空间包围盒。 */
XGE_API int xgeSvgGetDrawBounds(xge_svg pSvg, xge_rect_t tDst, float fTolerance, xge_rect_t* pBounds);
/* 用户坐标命中测试（含容差）。 */
XGE_API int xgeSvgContainsPoint(xge_svg pSvg, float fX, float fY, float fTolerance, int* pContains);
/* 绘制空间命中测试：坐标先经 tDst 适配变换再测试。 */
XGE_API int xgeSvgDrawContainsPoint(xge_svg pSvg, xge_rect_t tDst, float fX, float fY, float fTolerance, int* pContains);
/* 绘制到目标矩形（自动 viewBox/纵横比适配；浮点坐标）。 */
XGE_API int xgeSvgDraw(xge_svg pSvg, xge_rect_t tDst, float fTolerance);
/* 像素对齐版本的 xgeSvgDraw。 */
XGE_API int xgeSvgDrawPx(xge_svg pSvg, xge_rect_t tDst, float fTolerance);
/* 离屏光栅化 URI 文档到调用方缓冲（RGBA8，行距 iStride 字节）。 */
XGE_API int xgeSvgRasterize(const char* sURI, int iWidth, int iHeight, void* pPixels, int iStride);
/* 离屏光栅化内存文档，语义同 xgeSvgRasterize。 */
XGE_API int xgeSvgRasterizeMemory(const void* pData, int iSize, int iWidth, int iHeight, void* pPixels, int iStride);
/* 加载 URI 文档并光栅化到纹理（iWidth×iHeight）。 */
XGE_API int xgeSvgTextureLoad(xge_texture pTexture, const char* sURI, int iWidth, int iHeight);
/* Rasterize an SVG URI with XGE_TEXTURE_COMPRESS_* creation flags. */
XGE_API int xgeSvgTextureLoadEx(xge_texture pTexture, const char* sURI, int iWidth, int iHeight, uint32_t iFlags);
/* 加载内存文档并光栅化到纹理。 */
XGE_API int xgeSvgTextureLoadMemory(xge_texture pTexture, const void* pData, int iSize, int iWidth, int iHeight);
/* Rasterize SVG memory with XGE_TEXTURE_COMPRESS_* creation flags. */
XGE_API int xgeSvgTextureLoadMemoryEx(xge_texture pTexture, const void* pData, int iSize, int iWidth, int iHeight, uint32_t iFlags);
/* Owned initialization counterparts. Output is NULL on failure; the native
 * record retains its engine obligation through final Texture release. */
XGE_API int xgeSvgTextureLoadExOwned(xge_texture* ppTexture, const char* sURI, int iWidth, int iHeight, uint32_t iFlags);
/* Rasterize a nonempty SVG byte span synchronously at positive dimensions
 * with XGE_TEXTURE_COMPRESS_* flags. The input is not retained. Clears
 * *ppTexture on failure; release the result with xgeTextureFree. */
XGE_API int xgeSvgTextureLoadMemoryExOwned(xge_texture* ppTexture, const void* pData, int iSize, int iWidth, int iHeight, uint32_t iFlags);
#endif
/* 创建形状批容器并预分配三角形容量。 */
#if XGE_ENABLE_2D
XGE_API int xgeShapeBatchInit(xge_shape_batch pBatch, uint32_t iColor, int iTriangleCapacity, uint32_t iFlags);
/* 释放形状批容器。 */
XGE_API void xgeShapeBatchFree(xge_shape_batch pBatch);
/* 清空批内容（保留容量）。 */
XGE_API void xgeShapeBatchClear(xge_shape_batch pBatch);
/* 向批追加一个三角形。 */
XGE_API int xgeShapeBatchTriangleFill(xge_shape_batch pBatch, xge_vec2_t tA, xge_vec2_t tB, xge_vec2_t tC);
/* 向批追加一个矩形（两个三角形）。 */
XGE_API int xgeShapeBatchRectFill(xge_shape_batch pBatch, xge_rect_t tRect);
/* 一次性提交并绘制批内全部三角形。 */
XGE_API int xgeShapeBatchFlush(xge_shape_batch pBatch);
#endif
/* 设置浮点视口矩形。 */
XGE_API void xgeViewportSet(xge_rect_t tRect);
/* 读取当前视口。 */
XGE_API xge_rect_t xgeViewportGet(void);
/* 恢复视口为全屏。 */
XGE_API void xgeViewportClear(void);
/* 设置浮点像素裁剪矩形。 */
XGE_API void xgeClipSet(xge_rect_t tRect);
/* 读取当前裁剪矩形。 */
XGE_API xge_rect_t xgeClipGet(void);
/* 清除裁剪，恢复全屏。 */
XGE_API void xgeClipClear(void);
/* 浮点矩形四舍五入取整。 */
XGE_API xge_rect_i_t xgeRectToPixelsNearest(xge_rect_t tRect);
/* 浮点矩形向外取整（包围盒扩张）。 */
XGE_API xge_rect_i_t xgeRectToPixelsOutward(xge_rect_t tRect);
/* 浮点矩形向内取整（收缩到整数内接）。 */
XGE_API xge_rect_i_t xgeRectToPixelsInward(xge_rect_t tRect);
/* 以整数像素坐标设置视口。 */
XGE_API void xgeViewportSetPixels(xge_rect_i_t tRect);
/* 读取整数像素视口。 */
XGE_API xge_rect_i_t xgeViewportGetPixels(void);
/* 以整数像素坐标设置裁剪矩形。 */
XGE_API void xgeClipSetPixels(xge_rect_i_t tRect);
/* 读取整数像素裁剪矩形。 */
XGE_API xge_rect_i_t xgeClipGetPixels(void);
typedef struct xge_clipboard_item_t {
	const char* sFormat;
	const void* pData;
	size_t iDataSize;
} xge_clipboard_item_t;

#define XGE_CLIPBOARD_FORMAT_TEXT_UTF8 "text/plain;charset=utf-8"
#define XGE_CLIPBOARD_FORMAT_HTML "text/html"
#define XGE_CLIPBOARD_FORMAT_IMAGE_PNG "image/png"

/* Prepare every representation before one publication: Windows uses one
 * OleSetClipboard; X11 serves TARGETS plus every custom binary target. Other
 * text-only backends reject multiple formats before writing anything.
 * Windows also provides CF_DIBV5 for a supported PNG representation.
 * Raw C entry points keep their explicit caller-managed code lifetime. */
XGE_API int xgeClipboardSetItems(const xge_clipboard_item_t* pItems, int iItemCount);
/* Publish 1..64 distinct formats using explicit, required V1 transfer
 * services. Windows wraps the data object before OleSetClipboard; a later
 * flush failure cannot guarantee rollback. */
XGE_API int xgeClipboardSetItemsWithTransfer(const xge_clipboard_item_t* items,
    int count,const xn_transfer_services_v1* services);
/* A cold Windows STA call initializes/balances OLE and flushes the prepared
 * data. Once OleSetClipboard succeeds, a later Flush failure is reported but
 * cannot promise OS rollback. Run-time exported COM references retain their
 * actual resident capsule/code capability until physical cleanup returns. */
/* Captures one generation snapshot. Lazy size/revision changes are rejected
 * before publication; immediate bytes stay pinned through the backend call. */
XGE_API int xgeDataObjectCopyToClipboardWithTransfer(xge_data_object data,
    const xn_transfer_services_v1* services);
/* Read a format into caller storage and return its full byte count.
 * Windows image/png can be converted from uncompressed CF_DIB(V5). */
XGE_API int xgeClipboardGetData(const char* sFormat, void* pData, size_t iCapacity);
/* Read one independent format snapshot on the engine creator thread. Release
 * a non-null result with xrtFree. A present empty payload returns NULL and zero;
 * an absent binary format returns XGE_ERROR_NOT_FOUND. The UTF-8 text format
 * follows xgeClipboardGetTextOwned. Outputs are cleared on failure. */
XGE_API int xgeClipboardGetDataOwned(const char* sFormat, void** ppData, size_t* piLength);
/* 写纯文本到剪贴板。 */
XGE_API void xgeClipboardSetText(const char* sText);
/* 读剪贴板纯文本；空剪贴板返回 NULL。 */
XGE_API const char* xgeClipboardGetText(void);
/* Read one independent UTF-8 snapshot on the engine creator thread.
 * The caller releases a non-null result with xrtFree. The length excludes
 * the terminator. Missing or empty text returns XGE_OK with NULL and zero.
 * On failure the result is cleared. X11 reads require an active clipboard. */
XGE_API int xgeClipboardGetTextOwned(char** psText, size_t* piLength);

/* 按键当前是否按住。 */
XGE_API int xgeKeyDown(int iKey);
/* 按键本帧是否刚按下。 */
XGE_API int xgeKeyPressed(int iKey);
/* 按键本帧是否产生自动重复。 */
XGE_API int xgeKeyRepeated(int iKey);
/* 按键本帧是否刚释放。 */
XGE_API int xgeKeyReleased(int iKey);
/* 标记按键已消费，屏蔽本帧后续默认处理。 */
XGE_API void xgeInputConsumeKey(int iKey);
/* 查询按键是否已被消费。 */
XGE_API int xgeInputKeyConsumed(int iKey);
/* 输出鼠标当前位置。 */
XGE_API void xgeMouseGet(float* pX, float* pY);
/* 输出鼠标本帧位移增量。 */
XGE_API void xgeMouseGetDelta(float* pDX, float* pDY);
/* 输出滚轮本帧滚动量（X/Y）。 */
XGE_API void xgeMouseGetWheel(float* pX, float* pY);
/* 鼠标键当前是否按住。 */
XGE_API int xgeMouseDown(int iButton);
/* 获取引擎默认文本字体实例。 */
XGE_API uint32_t xgeTextGet(void);
/*
 * Ordered input is the preferred API for UI integrations. The legacy key,
 * text and IME getters remain available as compatibility views; consumers
 * should choose one model and must not expect two independent deliveries.
 */
XGE_API int xgeInputEventGet(xge_input_event_t* pEvent);
/* 向输入事件队列追加合成事件。 */
XGE_API int xgeInputEventPost(const xge_input_event_t* pEvent);
/* Creator thread. Shares the ordered queue with Get. On NEED_BUFFER returns
 * head metadata (including the required byte length) without popping or writing
 * text. READY copies the counted bytes, with no terminator. EMPTY clears the
 * metadata. Negative errors leave both outputs untouched. The lifetime of a
 * previously returned Get text pointer is unchanged by Read. */
XGE_API int xgeInputEventRead(xge_input_event_info_t* pInfo, void* pText, size_t iCapacity);
/* Creator thread. Copies counted text before returning. The byte count wins
 * over pInfo->iTextSize. The queue assigns the sequence and synthetic flag. */
XGE_API int xgeInputEventPostData(const xge_input_event_info_t* pInfo, const void* pText, size_t iTextSize);
/* 待轮询事件数量。 */
XGE_API int xgeInputEventPendingCount(void);
/* 队列饱和丢弃的事件累计数（诊断用）。 */
XGE_API uint64_t xgeInputEventDroppedCount(void);
/* 读取输入法启用状态。 */
XGE_API int xgeImeGetEnabled(void);
/* 开关输入法（完整实现仅 Windows TSF，其他平台无后端）。 */
XGE_API int xgeImeSetEnabled(int bEnabled);
/* 读取输入法模式（NATIVE/COMPOSITION/FULL）。 */
XGE_API int xgeImeGetMode(void);
/* 设置输入法模式；FULL 为自绘候选窗模式（仅 Windows TSF）。 */
XGE_API int xgeImeSetMode(int iMode);
/* FULL mode hides native candidate UI only while a complete presenter is ready. */
XGE_API int xgeImeSetCandidatePresenterReady(int bReady);
/* 设置组合串目标矩形（候选窗定位锚点）。 */
XGE_API int xgeImeSetCandidateRect(xge_rect_t tRect);
/* 读取候选窗锚点矩形。 */
XGE_API int xgeImeGetCandidateRect(xge_rect_t* pRect);
/* 注册文本客户端回调（组合串提交/替换范围/快照回推）。 */
XGE_API int xgeImeSetTextClient(const xge_ime_text_client_t* pClient);
/* Windows TSF, on the engine creator thread. Shares the legacy client slot.
 * Calls the candidate before replacing the current client. A failed
 * snapshot leaves the current client installed; a retired owner cannot
 * republish from its Drop. NULL clears the slot. */
XGE_API int xgeImeSetTextClientOwned(xge_ime_text_output_proc onSnapshot,
	void* pUser, const xge_callback_owner_t* pOwner);
/* Supply one snapshot during the callback. Text and offsets count UTF-8
 * bytes. documentSize=-1 leaves the document length unspecified. The
 * callback-scoped output consumes the bytes synchronously as UTF-16. */
XGE_API int xgeImeTextOutputSet(xge_ime_text_output_t* pOutput, const char* sText,
	int iTextSize, int iSelectionStart, int iSelectionEnd,
	int iDocumentOffset, int iDocumentSize, uint32_t iRevision);
/* 通知输入法文本客户端内容已变更（同步组合状态）。 */
XGE_API int xgeImeRefreshTextClient(void);
/* 输出候选列表信息（条数/页/当前选择）。 */
XGE_API int xgeImeCandidateGetInfo(xge_ime_candidate_info_t* pInfo);
/* Returns the complete UTF-8 byte length, excluding the terminator. */
XGE_API int xgeImeCandidateGetText(int iIndex, char* sText, int iCapacity);
/* 选中指定候选并发送给输入法。 */
XGE_API int xgeImeCandidateSelect(int iIndex);
/* 结束候选交互（自绘窗关闭并提交状态）。 */
XGE_API int xgeImeCandidateFinalize(void);
/* sText remains valid until the next xgeImeEventGet call or xgeUnit. */
XGE_API int xgeImeEventGet(xge_ime_event_t* pEvent);
/* Creator thread. Returns XGE_INPUT_READ_* (or a negative error).
 * NEED_BUFFER publishes the byte length without consuming the event or
 * writing to pText. READY copies only the counted bytes, without a NUL. */
XGE_API int xgeImeEventRead(xge_ime_event_info_t* pInfo, void* pText, size_t iCapacity);
/* 当前触摸点数量（最多 8 点）。 */
XGE_API int xgeTouchGetCount(void);
/* 按索引取触摸点状态。 */
XGE_API int xgeTouchGet(int iIndex, xge_touch_point_t* pPoint);
/* 按触摸 ID 查找触摸点；不存在返回 XGE_ERROR_NOT_FOUND。 */
XGE_API int xgeTouchFind(uint64_t iId, xge_touch_point_t* pPoint);
/* 手柄是否连接。 */
XGE_API int xgeGamepadConnected(int iGamepad);
/* 输出手柄完整状态（按钮位与轴值）。 */
XGE_API int xgeGamepadGetState(int iGamepad, xge_gamepad_state_t* pState);
/* 手柄按钮当前是否按住。 */
XGE_API int xgeGamepadButtonDown(int iGamepad, uint32_t iButton);
/* 手柄按钮本帧是否刚按下。 */
XGE_API int xgeGamepadButtonPressed(int iGamepad, uint32_t iButton);
/* 手柄按钮本帧是否刚释放。 */
XGE_API int xgeGamepadButtonReleased(int iGamepad, uint32_t iButton);
/* 读取手柄轴值 [-1,1]。 */
XGE_API float xgeGamepadAxis(int iGamepad, int iAxis);
/* 注入手柄连接状态（引擎无系统手柄事件源，需外部桥接）。 */
XGE_API int xgeGamepadSetConnected(int iGamepad, int bConnected);
/* 注入手柄完整状态（引擎无系统手柄事件源，需外部桥接）。 */
XGE_API int xgeGamepadSetState(int iGamepad, const xge_gamepad_state_t* pState);

/* CPU 2D particles. Simulation needs no window, GPU, Sprite, XUI or animation player.
 * All world operations are single-threaded; callbacks must not mutate the world.
 * Descriptions are copied. Renderer resource bindings are separate from simulation.
 * See docs/guide/PARTICLES.md for units, time, ownership and capacity contracts. */
#define XGE_PARTICLE_MAX_KEYS 8
#define XGE_PARTICLE_MAX_BURSTS 16
#define XGE_PARTICLE_MAX_EMITTERS 16
#define XGE_PARTICLE_NO_EMITTER (-1)
#define XGE_PARTICLE_CURVE_LINEAR 0
#define XGE_PARTICLE_CURVE_STEP 1
#define XGE_PARTICLE_CURVE_HERMITE 2
#define XGE_PARTICLE_SHAPE_POINT 0
#define XGE_PARTICLE_SHAPE_LINE 1
#define XGE_PARTICLE_SHAPE_RECT 2
#define XGE_PARTICLE_SHAPE_CIRCLE 3
#define XGE_PARTICLE_SHAPE_RING 4
#define XGE_PARTICLE_SHAPE_CONE 5
#define XGE_PARTICLE_SPACE_WORLD 0
#define XGE_PARTICLE_SPACE_LOCAL 1
#define XGE_PARTICLE_PLAYING 0
#define XGE_PARTICLE_PAUSED 1
#define XGE_PARTICLE_DRAINING 2
#define XGE_PARTICLE_FINISHED 3
#define XGE_PARTICLE_EVENT_BIRTH 0
#define XGE_PARTICLE_EVENT_DEATH 1
#define XGE_PARTICLE_EVENT_COLLISION 2
#define XGE_PARTICLE_EVENT_FINISHED 3
#define XGE_PARTICLE_COLLISION_NONE 0
#define XGE_PARTICLE_COLLISION_BOUNCE 1
#define XGE_PARTICLE_COLLISION_KILL 2
#define XGE_PARTICLE_CULL_DRAW 0
#define XGE_PARTICLE_CULL_PAUSE 1
#define XGE_PARTICLE_CULL_CLEAR 2

typedef struct xge_particle_definition_t* xge_particle_definition;
typedef struct xge_particle_world_t* xge_particle_world;
typedef struct xge_particle_renderer_t* xge_particle_renderer;
typedef uint64_t xge_particle_effect; /* World-scoped generational handle; zero invalid. */

typedef struct xge_particle_range_t { float fMin, fMax; } xge_particle_range_t;
typedef struct xge_particle_key_t {
	float fTime, fValue, fInTangent, fOutTangent;
} xge_particle_key_t;
typedef struct xge_particle_curve_t {
	int iCount, iInterpolation;
	xge_particle_key_t arrKeys[XGE_PARTICLE_MAX_KEYS];
} xge_particle_curve_t;
typedef struct xge_particle_color_key_t { float fTime; uint32_t iColor; } xge_particle_color_key_t;
typedef struct xge_particle_gradient_t {
	int iCount;
	xge_particle_color_key_t arrKeys[XGE_PARTICLE_MAX_KEYS];
} xge_particle_gradient_t;
typedef struct xge_particle_burst_t { float fTime; uint32_t iCount; } xge_particle_burst_t;
typedef struct xge_particle_subemitter_t {
	int iEmitter;
	uint32_t iCount;
	float fInheritVelocity;
} xge_particle_subemitter_t;

typedef struct xge_particle_emitter_t {
	char sName[64], sTexture[128], sMaterial[64]; /* Logical resource names, not loaded by the CPU core. */
	uint32_t iMaxParticles;
	int bAutomatic, bLoop, iSpace, iShape;
	float fDelay, fDuration, fRate, fRateOverDistance;
	xge_vec2_t tOffset, tShapeSize;
	float fRadius, fInnerRadius, fDirection, fSpread;
	xge_particle_range_t tLife, tSpeed, tSize, tRotation, tAngularVelocity, tStartFrame;
	uint32_t iColorMin, iColorMax;
	xge_particle_curve_t tSizeOverLife, tSpeedOverLife, tAlphaOverLife;
	xge_particle_gradient_t tColorOverLife;
	xge_vec2_t tGravity;
	float fDrag, fRadialAcceleration, fTangentialAcceleration, fInheritVelocity;
	float fNoiseStrength, fNoiseFrequency, fNoiseScroll;
	float fAspect, fStretch;
	int bAlignVelocity, bScreenSpace, iBlend, iLayer, iOrder;
	xge_rect_t tTextureRect; /* Pixel rectangle; zero width/height selects the whole texture. */
	int iColumns, iRows;
	float fFramesPerSecond; /* Zero fits the sheet to particle lifetime. */
	int iCollision;
	float fCollisionRadius, fRestitution, fFriction;
	int iBurstCount;
	xge_particle_burst_t arrBursts[XGE_PARTICLE_MAX_BURSTS];
	xge_particle_subemitter_t arrSubEmitters[3]; /* Birth, death, collision; acyclic only. */
} xge_particle_emitter_t;

typedef struct xge_particle_transform_t {
	xge_vec2_t tPosition, tScale;
	float fRotation; /* Radians; scale components must be positive. */
} xge_particle_transform_t;
typedef struct xge_particle_parameters_t {
	float fRateScale, fSpeedScale, fSizeScale, fTimeScale;
	uint32_t iTint;
} xge_particle_parameters_t;
typedef struct xge_particle_play_t {
	xge_particle_transform_t tTransform;
	xge_particle_parameters_t tParameters;
	uint64_t iSeed;
	int bAutoRelease, iCullPolicy;
} xge_particle_play_t;

typedef struct xge_particle_hit_t {
	xge_vec2_t tPosition, tNormal; /* Swept particle center and outward unit normal in world/screen space. */
	float fFraction; /* [0,1] along the queried segment. */
} xge_particle_hit_t;
typedef int (*xge_particle_collision_proc)(xge_vec2_t tFrom, xge_vec2_t tTo,
	float fRadius, xge_particle_hit_t* pHit, void* pUser);
typedef struct xge_particle_world_desc_t {
/* 五个容量上限：效果实例/全局粒子/事件队列/单步生成/单次更新子步（超限丢弃并计数）。 */
	uint32_t iMaxEffects, iMaxParticles, iMaxEvents, iMaxSpawnPerStep, iMaxSubsteps;
/* 固定仿真步长（秒）。 */
	float fFixedStep;
/* 碰撞响应回调；NULL 关闭碰撞。 */
	xge_particle_collision_proc pCollision;
/* 碰撞回调用户指针。 */
	void* pCollisionUser;
} xge_particle_world_desc_t;
typedef struct xge_particle_event_t {
	int iType, iEmitter;
	xge_particle_effect iEffect;
	uint64_t iParticle;
	xge_vec2_t tPosition, tVelocity;
} xge_particle_event_t;
typedef struct xge_particle_snapshot_t {
	xge_particle_effect iEffect;
	xge_particle_definition pDefinition; /* Borrowed during Visit only. */
	uint64_t iParticle;
	int iEmitter;
	xge_vec2_t tPosition, tVelocity, tSize;
	float fAge, fLife, fRotation, fFrame;
	uint32_t iColor;
} xge_particle_snapshot_t;
typedef int (*xge_particle_visit_proc)(const xge_particle_snapshot_t* pParticle, void* pUser);
typedef struct xge_particle_stats_t {
	uint32_t iActiveEffects, iCachedEffects, iLiveParticles, iPeakParticles, iPendingEvents;
	uint64_t iSpawned, iDroppedParticles, iDroppedEvents, iCollisions, iSteps;
	double fDroppedTime, fLastUpdateSeconds;
} xge_particle_stats_t;

/* 发射器描述重置为默认值。 */
#if XGE_ENABLE_PARTICLES
XGE_API void xgeParticleEmitterInit(xge_particle_emitter_t* pEmitter);
/* 世界描述重置为默认值。 */
XGE_API void xgeParticleWorldDescInit(xge_particle_world_desc_t* pDesc);
/* 播放参数重置为默认值。 */
XGE_API void xgeParticlePlayInit(xge_particle_play_t* pPlay);
/* 采样 Hermite 关键帧曲线；无关键帧时返回 fDefault。 */
XGE_API float xgeParticleCurveEval(const xge_particle_curve_t* pCurve, float fTime, float fDefault);
/* 采样颜色渐变；无关键帧时返回 iDefault。 */
XGE_API uint32_t xgeParticleGradientEval(const xge_particle_gradient_t* pGradient, float fTime, uint32_t iDefault);
/* 以发射器数组创建粒子定义。 */
XGE_API int xgeParticleDefinitionCreate(xge_particle_definition* ppDefinition,
	const xge_particle_emitter_t* pEmitters, int iCount);
/* 定义引用计数加一。 */
XGE_API void xgeParticleDefinitionAddRef(xge_particle_definition pDefinition);
/* Share immutable emitter data by acquiring one independent reference.
 * On failure, a non-NULL output is set to NULL. */
XGE_API int xgeParticleDefinitionShareOwned(xge_particle_definition pDefinition,
	xge_particle_definition* ppDefinition);
/* 定义引用计数减一，归零时释放。 */
XGE_API void xgeParticleDefinitionFree(xge_particle_definition pDefinition);
/* 读取定义内发射器数量。 */
XGE_API int xgeParticleDefinitionCount(xge_particle_definition pDefinition);
/* 按索引取出发射器描述。 */
XGE_API int xgeParticleDefinitionGet(xge_particle_definition pDefinition, int iEmitter, xge_particle_emitter_t* pOut);
/* JSON and XSON share schema version 1. Output is UTF-8, freed with xrtFree.
 * Invalid input leaves *ppDefinition NULL. Error text is optional and bounded. */
XGE_API int xgeParticleDefinitionParse(xge_particle_definition* ppDefinition, const char* sText,
	size_t iSize, int bXson, char* sError, size_t iErrorSize);
/* 从 URI 加载并解析定义；失败时 sError 输出原因。 */
XGE_API int xgeParticleDefinitionLoad(xge_particle_definition* ppDefinition, const char* sURI,
	int bXson, char* sError, size_t iErrorSize);
/* 序列化定义为 JSON/XSON 文本；*ppText 由调用方释放。 */
XGE_API int xgeParticleDefinitionStringify(xge_particle_definition pDefinition, int bXson, char** ppText, size_t* pSize);
/* 创建粒子仿真世界（纯 CPU 定步长）。 */
XGE_API int xgeParticleWorldCreate(xge_particle_world* ppWorld, const xge_particle_world_desc_t* pDesc);
/* Explicit creator-thread/shared ownership over the SAME native world. These
 * factories currently reject borrowed collision callbacks/users; an owned
 * callback registration must supply its own lifetime contract. NULL desc uses
 * native defaults. Code owner Hold/Drop obey xge_callback_owner_t, including
 * the complete native return tail. The raw Create/Free contract is unchanged. */
XGE_API int xgeParticleWorldCreateOwned(xge_particle_world* ppWorld, const xge_particle_world_desc_t* pDesc);
/* Snapshot the descriptor before holding the optional code owner. The
 * world retains that owner through finalization. Borrowed collision hooks
 * and user data are rejected; failure clears *ppWorld. */
XGE_API int xgeParticleWorldCreateOwnedWithCode(xge_particle_world* ppWorld,
	const xge_particle_world_desc_t* pDesc, const xge_callback_owner_t* pCodeOwner);
/* Acquire a creator-thread reference to the same managed simulation,
 * not a copy. Raw worlds are rejected; failure clears *ppWorld. */
XGE_API int xgeParticleWorldShareOwned(xge_particle_world pWorld, xge_particle_world* ppWorld);
/* Creator-thread registration on a managed world; rejected while simulating,
 * visiting or replacing a callback. Publication owns one owner reference and
 * each invocation holds an independent return snapshot. NULL owner retains
 * the explicit resident C callback/user contract; language callers supply a
 * traced owner. Clear with NULL proc/user/owner. Hold/Drop run outside locks.
 * Owned callbacks return 0=no hit, 1=valid hit, negative=checked failure; other
 * values/invalid hits fail. Raw Create's borrowed boolean callback is unchanged.
 * Update/Prewarm stop at the first failure, keep earlier partial work, reset
 * busy/event-suppression and do not replay unexecuted steps automatically. */
XGE_API int xgeParticleWorldSetCollisionOwned(xge_particle_world pWorld,
	xge_particle_collision_proc proc, void* pUser, const xge_callback_owner_t* pOwner);
/* consumed is authoritative even if cleanup returns a checked failure. Active
 * calls own independent references, so owner release cannot free their body. */
XGE_API int xgeParticleWorldReleaseOwnerChecked(xge_particle_world pWorld, bool* pConsumed);
/* Free an idle raw world or release one managed reference. NULL succeeds.
 * An error can follow consumption; use xgeParticleWorldReleaseOwnerChecked
 * instead if retries are needed. */
XGE_API int xgeParticleWorldFreeChecked(xge_particle_world pWorld);
/* Borrow the world's XRT reference without retaining it. Its trace visits
 * the code and collision owners. NULL and raw worlds yield zero. */
XGE_API xrtownershipref xgeParticleWorldOwnership(xge_particle_world pWorld);
/* Get the static managed-world hold/drop and collection adapter, or NULL
 * for a reference outside this family. */
XGE_API const xrtownershipadapterv1* xgeParticleWorldOwnershipAdapterV1(xrtownershipref ref);
/* Get the static world readiness and claim-preparation hooks, or NULL
 * for a non-world reference. */
XGE_API const xrtownershippreparationv1* xgeParticleWorldOwnershipPreparationV1(xrtownershipref ref);
/* Get the static world busy probe for collection, or NULL for a non-world
 * reference. Active simulation and callback visits keep the world busy. */
XGE_API const xrtownershipquiescencev1* xgeParticleWorldOwnershipQuiescenceV1(xrtownershipref ref);
/* Get the static world finish and checked-drop hooks, or NULL for a
 * non-world reference. Finish releases the code owner. */
XGE_API const xrtownershipfinishv2* xgeParticleWorldOwnershipCompletionV2(xrtownershipref ref);
/* Get the static world finalization hooks, or NULL for a non-world
 * reference. Cleanup can complete despite a collision owner Drop error. */
XGE_API const xrtownershipfinalizationv1* xgeParticleWorldOwnershipFinalizationV1(xrtownershipref ref);
/* Test for a world reference not yet in finalization or later cleanup.
 * This neither checks the creator thread nor rules out an active simulation. */
XGE_API bool xgeParticleWorldOwnershipReadReady(xrtownershipref ref);
/* 释放世界（不影响定义）。 */
XGE_API void xgeParticleWorldFree(xge_particle_world pWorld);
/* Reserve caches inactive instances and their buffers; partial success is retained on OOM. */
XGE_API int xgeParticleWorldReserve(xge_particle_world pWorld, xge_particle_definition pDefinition, uint32_t iCount);
/* 在世界中播放一个效果实例；*pEffect 输出效果句柄。 */
XGE_API int xgeParticlePlay(xge_particle_world pWorld, xge_particle_definition pDefinition,
	const xge_particle_play_t* pPlay, xge_particle_effect* pEffect);
/* 释放效果实例（立即移除）。 */
XGE_API int xgeParticleRelease(xge_particle_world pWorld, xge_particle_effect iEffect);
/* 以指定随机种子重置效果重新播放。 */
XGE_API int xgeParticleRestart(xge_particle_world pWorld, xge_particle_effect iEffect, uint64_t iSeed);
/* 暂停/继续效果仿真。 */
XGE_API int xgeParticlePause(xge_particle_world pWorld, xge_particle_effect iEffect, int bPaused);
/* 停止效果；bClear 为真时立即清空粒子。 */
XGE_API int xgeParticleStop(xge_particle_world pWorld, xge_particle_effect iEffect, int bClear);
/* 设置效果实例的发射变换。 */
XGE_API int xgeParticleSetTransform(xge_particle_world pWorld, xge_particle_effect iEffect, const xge_particle_transform_t* pTransform);
/* 覆盖效果实例的运行参数。 */
XGE_API int xgeParticleSetParameters(xge_particle_world pWorld, xge_particle_effect iEffect, const xge_particle_parameters_t* pParameters);
/* 设置效果实例可见性。 */
XGE_API int xgeParticleSetVisible(xge_particle_world pWorld, xge_particle_effect iEffect, int bVisible);
/* 读取效果实例状态（播放/暂停/结束）。 */
XGE_API int xgeParticleState(xge_particle_world pWorld, xge_particle_effect iEffect);
/* 输出效果粒子包围盒。 */
XGE_API int xgeParticleBounds(xge_particle_world pWorld, xge_particle_effect iEffect, xge_rect_t* pBounds);
/* Manual emission returns actual count through pSpawned; capacity loss is reported in stats. */
XGE_API int xgeParticleEmit(xge_particle_world pWorld, xge_particle_effect iEffect, int iEmitter, uint32_t iCount, uint32_t* pSpawned);
/* 推进世界仿真（定步长累积，fDeltaSeconds 秒）。 */
XGE_API int xgeParticleUpdate(xge_particle_world pWorld, double fDeltaSeconds);
/* Prewarm simulates this effect only; public events suppressed, internal subemitters still run. */
XGE_API int xgeParticlePrewarm(xge_particle_world pWorld, xge_particle_effect iEffect, float fSeconds);
/* 遍历世界存活粒子并回调（自绘渲染用）。 */
XGE_API int xgeParticleVisit(xge_particle_world pWorld, xge_particle_visit_proc pVisit, void* pUser);
/* Poll one event. Returns 1 for an event, 0 for empty, or a negative error. */
XGE_API int xgeParticleEventPoll(xge_particle_world pWorld, xge_particle_event_t* pEvent);
/* Checked poll. On success, *pAvailable says whether pEvent was written. */
XGE_API int xgeParticleWorldPollEvent(xge_particle_world pWorld, bool* pAvailable, xge_particle_event_t* pEvent);
/* 读取世界运行统计（存活数/丢弃计数等）。 */
XGE_API xge_particle_stats_t xgeParticleStats(xge_particle_world pWorld);
/* Optional collision query helpers; plane's allowed side is dot(P, normal) >= offset. */
XGE_API int xgeParticleCollidePlane(xge_vec2_t tFrom, xge_vec2_t tTo, float fRadius,
	xge_vec2_t tNormal, float fOffset, xge_particle_hit_t* pHit);
/* 粒子扫掠与矩形碰撞检测（纯函数，世界无关）。 */
XGE_API int xgeParticleCollideRect(xge_vec2_t tFrom, xge_vec2_t tTo, float fRadius,
	xge_rect_t tRect, xge_particle_hit_t* pHit);
/* Checked sweeps distinguish invalid arguments from a miss. A miss only sets pHit to false. */
XGE_API int xgeParticleSweepPlane(xge_vec2_t tFrom, xge_vec2_t tTo, float fRadius,
	xge_vec2_t tNormal, float fOffset, bool* pHit, xge_particle_hit_t* pContact);
/* Sweep against a positive-size rectangle expanded by a nonnegative
 * radius. Both outputs are required. A miss returns XGE_OK and sets only
 * *pHit to false; invalid arguments leave both outputs unchanged. */
XGE_API int xgeParticleSweepRect(xge_vec2_t tFrom, xge_vec2_t tTo, float fRadius,
	xge_rect_t tRect, bool* pHit, xge_particle_hit_t* pContact);

/* Renderer holds references to definitions, textures and shader resources.
 * Their caller-owned C structs must remain alive until unbound/renderer destruction. */
XGE_API int xgeParticleRendererCreate(xge_particle_renderer* ppRenderer, uint32_t iCapacity, uint32_t iBatchCapacity);
/* Creator-thread renderer. Holds a graphics lifetime reservation and only binds
 * textures and shaders with refcounted storage. The material is snapshotted. */
XGE_API int xgeParticleRendererCreateOwned(xge_particle_renderer* ppRenderer, uint32_t iCapacity, uint32_t iBatchCapacity);
/* Destroy either renderer kind; an owned renderer must be released on its
 * creating thread. Wrong-thread or BUSY failures leave the required
 * *pConsumed false. NULL is a successful no-op with true. Once storage is
 * freed, *pConsumed is true even if graphics lifetime release fails. */
XGE_API int xgeParticleRendererReleaseOwnerChecked(xge_particle_renderer pRenderer, bool* pConsumed);
/* Return teardown status without the consumption flag. Use
 * xgeParticleRendererReleaseOwnerChecked if deciding whether to retry. */
XGE_API int xgeParticleRendererFreeChecked(xge_particle_renderer pRenderer);
/* 释放粒子渲染器。 */
XGE_API void xgeParticleRendererFree(xge_particle_renderer pRenderer);
/* 为定义的指定发射器绑定纹理/材质。 */
XGE_API int xgeParticleRendererBind(xge_particle_renderer pRenderer, xge_particle_definition pDefinition,
	int iEmitter, xge_texture pTexture, const xge_material_t* pMaterial);
/* 解除定义的渲染绑定。 */
XGE_API int xgeParticleRendererUnbind(xge_particle_renderer pRenderer, xge_particle_definition pDefinition);
/* Explicit view rectangle uses the same coordinates as particles; NULL disables draw culling.
 * Missing bindings draw a white quad. Simulation culling is controlled via SetVisible. */
XGE_API int xgeParticleRender(xge_particle_renderer pRenderer, xge_particle_world pWorld, const xge_rect_t* pView);
#endif



#if XGE_ENABLE_INPUT_ACTIONS
#define XGE_ACTION_KEY 0
#define XGE_ACTION_MOUSE_BUTTON 1
#define XGE_ACTION_GAMEPAD_BUTTON 2
#define XGE_ACTION_GAMEPAD_AXIS 3
typedef struct xge_actions xge_actions;
typedef struct xge_action_binding_t {
    int type, device; /* Gamepad 0..3, or -1 for strongest connected device. */
    uint32_t code; /* Key code, mouse/button bit, or axis index. */
    float scale;
} xge_action_binding_t;
typedef struct xge_action_state_t { float value;int down,pressed,released; } xge_action_state_t;
typedef float (*xge_action_read_proc)(const xge_action_binding_t *binding,void *user);
/* Fixed capacities; actions are application-defined indices. CPU-only. */
XGE_API int xgeActionsCreate(uint32_t action_count,uint32_t binding_capacity,xge_actions **out);
/* Destroy the action map and its bindings. NULL or an update in progress
 * is a no-op; use xgeActionsFreeChecked to detect a busy map. */
XGE_API void xgeActionsFree(xge_actions *actions);
/* Serialized by the caller. A read callback may query state, but mutation,
 * nested update and destruction return BUSY until that update completes.
 * Legacy void Free/Reset leave the object unchanged when busy. */
XGE_API int xgeActionsFreeChecked(xge_actions *actions);
/* Append a copy of binding with finite scale in [-16,16]. Return
 * XGE_ERROR_BUFFER_TOO_SMALL when the map's shared binding capacity is full. */
XGE_API int xgeActionsBind(xge_actions *actions,uint32_t action,const xge_action_binding_t *binding);
/* Remove all bindings for this action and zero its state immediately.
 * Keep its deadzone and enabled setting. */
XGE_API int xgeActionsClearBindings(xge_actions *actions,uint32_t action);
/* Set a finite threshold in [0,1) for subsequent updates. Magnitudes at
 * or below it become zero; the remaining range is rescaled to [0,1]. */
XGE_API int xgeActionsSetDeadzone(xge_actions *actions,uint32_t action,float deadzone);
/* Accept only 0 or 1. Disabling keeps bindings but immediately clears
 * state without a release edge and skips sampling until re-enabled. */
XGE_API int xgeActionsSetEnabled(xge_actions *actions,uint32_t action,int enabled);
/* Once per input frame, before querying. NULL read polls XGE and honors consumed
 * keys. Custom read returns finite [-1,1]; invalid input preserves all states.
 * Opposing bindings sum, clamp, then apply a rescaled deadzone. No allocations. */
XGE_API int xgeActionsUpdate(xge_actions *actions,xge_action_read_proc read,void *user);
/* Copy the action state without consuming its edges. During a read
 * callback this returns the state from before the current update. */
XGE_API int xgeActionsGet(const xge_actions *actions,uint32_t action,xge_action_state_t *out);
/* Focus loss: clears values/edges without generating synthetic release events. */
XGE_API void xgeActionsReset(xge_actions *actions);
/* Clear all action states without release edges, preserving bindings and
 * settings. Return XGE_ERROR_BUSY without changes during an update. */
XGE_API int xgeActionsResetChecked(xge_actions *actions);
#endif

#if XGE_ENABLE_3D
/* Right-handed, Y up, metres and radians; column-major matrices. Scene mutation
 * and GPU calls are serialized by the caller. Nodes belong to their scene;
 * zero is the root parent. Stale and foreign handles are rejected. Destroying
 * a node destroys descendants. Reparenting retains the local matrix. */
typedef struct xge3d_scene xge3d_scene;
typedef struct xge3d_mesh xge3d_mesh;
typedef struct xge3d_mesh_geometry xge3d_mesh_geometry;
typedef struct xge3d_renderer xge3d_renderer;
typedef struct xge3d_target xge3d_target;
typedef struct xge3d_texture xge3d_texture;
typedef struct xge3d_material xge3d_material;
typedef struct xge3d_material_snapshot xge3d_material_snapshot;
typedef struct xge3d_environment xge3d_environment;
#if XGE3D_ENABLE_ASYNC
typedef struct xge3d_loader xge3d_loader;
#endif
#if XGE3D_ENABLE_TERRAIN
typedef struct xge3d_terrain xge3d_terrain;
#endif
#if XGE3D_ENABLE_ANIMATION
typedef struct xge3d_clip xge3d_clip;
typedef struct xge3d_animator xge3d_animator;
#endif
#if XGE3D_ENABLE_MODEL
typedef struct xge3d_model xge3d_model;
#endif
typedef struct xge3d_vec3_t { float x, y, z; } xge3d_vec3_t;
typedef struct xge3d_dvec3_t { double x, y, z; } xge3d_dvec3_t;
typedef struct xge3d_aabb_t { xge3d_vec3_t min, max; } xge3d_aabb_t;
typedef struct xge3d_sphere_t { xge3d_vec3_t center; float radius; } xge3d_sphere_t;
typedef struct xge3d_quat_t { float x, y, z, w; } xge3d_quat_t;
typedef struct xge3d_mat4_t { float m[16]; } xge3d_mat4_t;
typedef struct xge3d_node_t { uint64_t slot, scene; } xge3d_node_t;
typedef struct xge3d_transform_t {
    xge3d_vec3_t position;
    xge3d_quat_t rotation;
    xge3d_vec3_t scale;
} xge3d_transform_t;
typedef struct xge3d_camera_t {
    xge3d_mat4_t view, projection;
    float near_z, far_z;
} xge3d_camera_t;
/* Vertices remain in local coordinates. Tangent.w is handedness. */
typedef struct xge3d_vertex_t {
    xge3d_vec3_t position, normal;
    float uv[2], tangent[4], uv1[2];
#if XGE3D_ENABLE_ANIMATION
    uint16_t joints[4];
    float weights[4];
#endif
} xge3d_vertex_t;
/* Sampler values follow glTF's standard numeric values; 0 selects defaults. */
typedef struct xge3d_sampler_t { int min_filter, mag_filter, wrap_u, wrap_v; } xge3d_sampler_t;
typedef struct xge3d_texture_desc_t {
    const xge_image_t *image; /* RGBA8, straight alpha; copied on creation. */
    int srgb;               /* 1 for color, 0 for normal/MR/occlusion data. */
    xge3d_sampler_t sampler;
} xge3d_texture_desc_t;
#define XGE3D_MAP_BASE_COLOR 0
#define XGE3D_MAP_METALLIC_ROUGHNESS 1
#define XGE3D_MAP_NORMAL 2
#define XGE3D_MAP_OCCLUSION 3
#define XGE3D_MAP_EMISSIVE 4
#define XGE3D_MAP_COUNT 5
#define XGE3D_ALPHA_OPAQUE 0
#define XGE3D_ALPHA_MASK 1
#define XGE3D_ALPHA_BLEND 2
typedef struct xge3d_texture_binding_t {
    xge3d_texture *texture;
    int texcoord; /* 0 or 1 */
    float offset[2], scale[2], rotation;
} xge3d_texture_binding_t;
typedef struct xge3d_material_desc_t {
    float base_color[4], metallic, roughness, emissive[3];
    float normal_scale, occlusion_strength, alpha_cutoff;
    int alpha_mode, double_sided, unlit;
    xge3d_texture_binding_t maps[XGE3D_MAP_COUNT];
} xge3d_material_desc_t;
/* Pointer-free material factors and texture coordinates. */
typedef struct xge3d_material_params_t {
    float base_color[4], metallic, roughness, emissive[3];
    float normal_scale, occlusion_strength, alpha_cutoff;
    int alpha_mode, double_sided, unlit;
} xge3d_material_params_t;
typedef struct xge3d_texture_mapping_t {
    int texcoord;
    float offset[2], scale[2], rotation;
} xge3d_texture_mapping_t;
typedef struct xge3d_material_settings_t {
    xge3d_material_params_t params;
    xge3d_texture_mapping_t maps[XGE3D_MAP_COUNT];
} xge3d_material_settings_t;
/* Texture inputs are borrowed during the call. Non-NULL slots are retained
 * by the material on success. Maps use the XGE3D_MAP_* order. */
typedef struct xge3d_material_state_t {
    xge3d_material_settings_t settings;
    xge3d_texture *base_color,*metallic_roughness,*normal,*occlusion,*emissive;
} xge3d_material_state_t;
typedef struct xge3d_mesh_desc_t {
    const xge3d_vertex_t *vertices;
    size_t vertex_count;
    const void *indices;
    size_t index_count;
    int index_bits; /* 16 or 32 for indexed triangles; 0 for non-indexed. */
} xge3d_mesh_desc_t;
typedef struct xge3d_lod_t { xge3d_mesh *mesh;float min_distance; } xge3d_lod_t;
typedef struct xge3d_ray_t { xge3d_vec3_t origin, direction; } xge3d_ray_t;
/* Equal square RGBA8 faces in +X,-X,+Y,-Y,+Z,-Z order. Rows follow GL cube
 * faces: +X(-Z,-Y), -X(+Z,-Y), +Y(+X,+Z), -Y(+X,-Z), +Z(+X,-Y), -Z(-X,-Y).
 * These pairs are each face's left-to-right and top-to-bottom world axes. */
typedef struct xge3d_environment_desc_t {
    const xge_image_t *faces[6];
    int srgb;
} xge3d_environment_desc_t;
typedef struct xge3d_cube_level_t { const xge_image_t *faces[6]; } xge3d_cube_level_t;
#if XGE3D_ENABLE_IBL
typedef struct xge3d_ibl_desc_t {
    xge3d_cube_level_t irradiance; /* Cosine convolution / pi, linear RGBA8. */
    const xge3d_cube_level_t *prefiltered; /* GGX; full mip chain, roughness 0..1. */
    size_t level_count;
    const xge_image_t *brdf; /* Linear RGBA8: R=scale, G=bias; X=NdotV, Y=roughness. */
} xge3d_ibl_desc_t;
#endif
typedef struct xge3d_hit_t {
    xge3d_node_t node, model_root;
    float distance;
    xge3d_vec3_t position, normal;
    size_t triangle;
} xge3d_hit_t;
#if XGE3D_ENABLE_LIGHTING
#define XGE3D_LIGHT_DIRECTIONAL 0
#define XGE3D_LIGHT_POINT 1
#define XGE3D_LIGHT_SPOT 2
#define XGE3D_MAX_LIGHTS 8
typedef struct xge3d_light_desc_t {
    int type;
    xge3d_vec3_t color, direction; /* Linear RGB; local direction of light travel. */
    float intensity, range, inner_angle, outer_angle;
#if XGE3D_ENABLE_SHADOW
    int casts_shadow; /* Directional/spot only; point shadows are unsupported. */
#endif
} xge3d_light_desc_t;
/* Intensity is lux for directional lights, candela for point/spot. Positional
 * lights use inverse-square falloff; range is metres, 0 means unbounded. Angles are
 * radians, 0 <= inner < outer < pi/2. Node transform supplies position/axes. */
XGE_API xge3d_light_desc_t xge3dLightDefault(int type);
/* 为场景节点设置灯光描述，传入 NULL 可移除节点灯光。 */
XGE_API int xge3dNodeSetLight(xge3d_scene *scene, xge3d_node_t node, const xge3d_light_desc_t *light);
#endif
#if XGE3D_ENABLE_SHADOW
#define XGE3D_SHADOW_CAST 1u
#define XGE3D_SHADOW_RECEIVE 2u
/* Per mesh node, not inherited; defaults to CAST|RECEIVE. Shadow layers still
 * filter casting. Receiving does not affect unlit materials or indirect light. */
XGE_API int xge3dNodeSetShadowFlags(xge3d_scene *scene, xge3d_node_t node, uint32_t flags);
/* Read the node's own CAST/RECEIVE bits before shadow layer filtering. */
XGE_API int xge3dNodeGetShadowFlags(xge3d_scene *scene, xge3d_node_t node, uint32_t *out);
#define XGE3D_MAX_CASCADES 4
#define XGE3D_MAX_SHADOW_SPOTS 2
#endif
typedef struct xge3d_shadow_settings_t {
    int resolution, cascades; /* Per map, 1..4 cascades; one sun and two spots. */
    float distance, split_lambda, blend, bias, normal_bias, filter_radius, depth_padding;
} xge3d_shadow_settings_t;
#if XGE3D_ENABLE_SHADOW
/* 返回阴影渲染的默认设置。 */
XGE_API xge3d_shadow_settings_t xge3dShadowDefault(void);
#endif
typedef struct xge3d_fog_settings_t {
    xge3d_vec3_t color; /* Linear RGB, blended before exposure and sRGB conversion. */
    float start, end; /* Metres along camera forward; 0 <= start < end. Sky is unchanged. */
} xge3d_fog_settings_t;
#if XGE3D_ENABLE_FOG
/* 返回线性雾效的默认设置。 */
XGE_API xge3d_fog_settings_t xge3dFogDefault(void);
#endif
typedef struct xge3d_render_desc_t {
    const xge3d_camera_t *camera;
    xge3d_target *target; /* NULL: current framebuffer and viewport. */
    float clear_color[4]; /* Display-encoded premultiplied RGBA, as in 2D. */
    uint32_t clear_flags;
    xge3d_environment *environment; /* Borrowed for this call; NULL has no sky. */
    float exposure; /* 0 selects 1; otherwise a positive linear multiplier. */
#if XGE3D_ENABLE_SHADOW
    const xge3d_shadow_settings_t *shadows; /* NULL disables shadow passes. */
#endif
#if XGE3D_ENABLE_IBL
    float ibl_intensity; /* >=0, default 0 disables indirect lighting. */
#endif
    int disable_culling; /* 0 uses conservative world bounds, including skin. */
    int disable_instancing; /* 0 batches compatible static opaque/mask meshes. */
#if XGE3D_ENABLE_FOG
    const xge3d_fog_settings_t *fog; /* Borrowed for this call; NULL disables fog. */
#endif
} xge3d_render_desc_t;
/* Value options usable with any 3D build. Feature-specific values are read
 * only when requested, and a build without that feature reports Unsupported. */
typedef struct xge3d_frame_options_t {
    float clear_color[4];
    uint32_t clear_flags;
    float exposure, ibl_intensity;
    int disable_culling, disable_instancing;
    int enable_shadows, enable_fog;
    xge3d_shadow_settings_t shadows;
    xge3d_fog_settings_t fog;
} xge3d_frame_options_t;
typedef struct xge3d_render_stats_t {
    uint32_t draw_calls;
    uint64_t triangles, upload_bytes;
    uint32_t shadow_draw_calls, shadow_maps;
    uint32_t visible_meshes, culled_meshes;
    uint32_t instanced_draw_calls;
    uint64_t instances; /* Instances submitted in instanced calls, all passes. */
} xge3d_render_stats_t;
#define XGE3D_CLEAR_COLOR 1u
#define XGE3D_CLEAR_DEPTH 2u

#define XGE3D_TRANSFORM_IDENTITY { {0,0,0}, {0,0,0,1}, {1,1,1} }

/* Create/load clears output on failure; do not replace live objects. CPU scene
 * and camera APIs work without xgeInit. Free scenes before attached resources. */
XGE_API int xge3dSceneCreate(xge3d_scene **out);
/* Shared creator-thread Scene ownership. Each successful Create/Share transfers
 * one reference. Release reports reference consumption separately from status;
 * a refused final release keeps the reference for a checked retry. Legacy
 * SceneCreate remains caller-serialized and has no ownership root.
 *
 * Direct C operations on an owned Scene require a matching AccessBegin/End
 * pair on its creator thread. The access pin spans the complete native call,
 * including borrowed outputs, and prevents physical destruction during it.
 * AccessEnd can consume the final reference: do not read scene afterwards.
 * Raw Node user_data is borrowed and is never traced or released. */
XGE_API int xge3dSceneCreateOwned(xge3d_scene **out);
/* On the creator thread, retain the same owned scene in *out. Legacy
 * scenes cannot be shared; failure leaves *out NULL. */
XGE_API int xge3dSceneShareOwned(xge3d_scene *scene,xge3d_scene **out);
/* Release one owned scene reference. Discard it iff *consumed is true;
 * a final release refused off the creator thread leaves it with the caller. */
XGE_API int xge3dSceneReleaseOwnerChecked(xge3d_scene *scene,bool *consumed);
/* Release one owned scene reference without reporting consumption. Use
 * SceneReleaseOwnerChecked if an error may require a retry. */
XGE_API int xge3dSceneReleaseChecked(xge3d_scene *scene);
/* Pin an owned scene on its creator thread. Calls may nest; match each
 * success with AccessEnd after the last use of borrowed results. */
XGE_API int xge3dSceneAccessBegin(xge3d_scene *scene);
/* End one creator-thread access. Without an active pin this returns
 * XGE_ERROR_INVALID_STATE. Dropping the last pin can destroy the scene. */
XGE_API int xge3dSceneAccessEnd(xge3d_scene *scene);
/* Borrow the scene's XRT ownership root without retaining it. NULL and
 * legacy scenes return an empty reference. */
XGE_API xrtownershipref xge3dSceneOwnership(xge3d_scene *scene);
/* Return the static hold/drop and claim/restore adapter for a scene
 * ownership reference, or NULL for an unrecognized reference. */
XGE_API const xrtownershipadapterv1* xge3dSceneOwnershipAdapterV1(xrtownershipref ref);
/* Return the scene preparation hooks or NULL for a non-scene reference.
 * Prepare requires the matching claim token and reports busy if not ready. */
XGE_API const xrtownershippreparationv1* xge3dSceneOwnershipPreparationV1(xrtownershipref ref);
/* Return the scene quiescence hooks or NULL for a non-scene reference.
 * Busy includes outstanding AccessBegin pins. */
XGE_API const xrtownershipquiescencev1* xge3dSceneOwnershipQuiescenceV1(xrtownershipref ref);
/* Return the scene finish and checked-drop hooks or NULL for a non-scene
 * reference. The finish step requires a cleared scene and its claim token. */
XGE_API const xrtownershipfinishv2* xge3dSceneOwnershipCompletionV2(xrtownershipref ref);
/* Return the scene finalization hooks or NULL for a non-scene reference.
 * With the matching claim token, check both Step's result and *complete. */
XGE_API const xrtownershipfinalizationv1* xge3dSceneOwnershipFinalizationV1(xrtownershipref ref);
/* Test creator-thread read eligibility without pinning the scene. A claim
 * blocks reads; a true result does not replace AccessBegin. */
XGE_API bool xge3dSceneOwnershipReadReady(xrtownershipref ref);
/* 销毁场景及其节点，附加资源仍按各自引用计数管理。 */
XGE_API void xge3dSceneFree(xge3d_scene *scene);
/* 返回场景当前节点数量。 */
XGE_API size_t xge3dSceneNodeCount(const xge3d_scene *scene);
/* Borrowed scene handles; out-of-range returns the zero handle. */
XGE_API xge3d_node_t xge3dSceneNodeAt(const xge3d_scene *scene, size_t index);
/* Scene matrices, cameras, rays and hits use coordinates relative to origin.
 * Rebase keeps root global translations in double precision. Applications
 * retain global game state; set the nearby origin before placing distant data. */
XGE_API int xge3dSceneSetOrigin(xge3d_scene *scene, xge3d_dvec3_t origin);
/* 返回场景当前的双精度世界原点。 */
XGE_API xge3d_dvec3_t xge3dSceneOrigin(const xge3d_scene *scene);
/* 以双精度全局坐标设置根节点位置。 */
XGE_API int xge3dNodeSetGlobalPosition(xge3d_scene *scene, xge3d_node_t root, xge3d_dvec3_t position);
/* 将双精度全局坐标转换为相对指定原点的单精度坐标。 */
XGE_API int xge3dRelativePosition(xge3d_dvec3_t origin, xge3d_dvec3_t global, xge3d_vec3_t *out);
/* 使用双精度全局观察点和目标更新相机视图。 */
XGE_API int xge3dCameraLookAtGlobal(xge3d_camera_t *camera, xge3d_dvec3_t origin,
    xge3d_dvec3_t eye, xge3d_dvec3_t target, xge3d_vec3_t up);
/* Constructs a view using double-precision origin subtraction before narrowing.
 * The output is unchanged on error. */
XGE_API int xge3dViewLookAtGlobal(xge3d_dvec3_t origin, xge3d_dvec3_t eye,
    xge3d_dvec3_t target, xge3d_vec3_t up, xge3d_mat4_t *out);
#if XGE3D_ENABLE_ANIMATION
/* Borrowed mesh-local joint matrices; invalidated by pose mutation or deletion.
 * Joint indices follow the source glTF Skin order. NOT_FOUND means no skin. */
XGE_API int xge3dNodeSkinMatrices(xge3d_scene *scene, xge3d_node_t node,
    const xge3d_mat4_t **out_matrices, size_t *out_count);
/* 返回渲染器单次蒙皮绘制支持的最大关节数。 */
XGE_API size_t xge3dRendererMaxJoints(const xge3d_renderer *renderer);
#endif
/* 在指定父节点下创建一个场景节点。 */
XGE_API int xge3dNodeCreate(xge3d_scene *scene, xge3d_node_t parent, xge3d_node_t *out);
/* 销毁节点及其子树并使对应句柄失效。 */
XGE_API int xge3dNodeDestroy(xge3d_scene *scene, xge3d_node_t node);
/* 更改节点父级并更新层级关系。 */
XGE_API int xge3dNodeSetParent(xge3d_scene *scene, xge3d_node_t node, xge3d_node_t parent);
/* 设置节点的父级局部 TRS 变换。 */
XGE_API int xge3dNodeSetTransform(xge3d_scene *scene, xge3d_node_t node, const xge3d_transform_t *transform);
/* Exact affine matrices preserve imported transforms, including shear. */
XGE_API int xge3dNodeSetMatrix(xge3d_scene *scene, xge3d_node_t node, const xge3d_mat4_t *matrix);
/* Parent-local matrix; root translations are relative to the scene origin.
 * Does not decompose imported affine transforms; failure leaves output intact. */
XGE_API int xge3dNodeGetLocalMatrix(xge3d_scene *scene,xge3d_node_t node,xge3d_mat4_t *out);
/* 计算并返回节点的世界变换矩阵。 */
XGE_API int xge3dNodeGetWorldMatrix(xge3d_scene *scene, xge3d_node_t node, xge3d_mat4_t *out);
/* 设置节点自身的可见状态，父级可见性仍会继承。 */
XGE_API int xge3dNodeSetVisible(xge3d_scene *scene, xge3d_node_t node, int visible);
/* Mesh creation copies CPU data, uploading once if a context is active;
 * otherwise it uploads on first render. Nodes retain meshes; caller releases
 * its reference with MeshFree. GPU upload/update/release and scene destruction
 * with uploaded meshes must run on the owning context thread. */
XGE_API int xge3dMeshCreate(const xge3d_mesh_desc_t *desc, xge3d_mesh **out);
/* Managed meshes reserve the graphics lifetime until the last native owner
 * releases them. Calls and references are confined to the graphics creator
 * thread. A NULL index array with count zero selects non-indexed triangles. */
XGE_API int xge3dMeshCreateOwned(const xge3d_vertex_t *vertices,size_t vertex_count,
    const uint16_t *indices,size_t index_count,xge3d_mesh **out);
/* Create a managed mesh by copying vertices and 32-bit indices. An index
 * count of zero selects non-indexed triangles. Failure clears *out. */
XGE_API int xge3dMeshCreateU32Owned(const xge3d_vertex_t *vertices,size_t vertex_count,
    const uint32_t *indices,size_t index_count,xge3d_mesh **out);
/* Retain the same mesh as a managed reference, promoting a legacy mesh on
 * success. Release the returned reference separately from the original. */
XGE_API int xge3dMeshShareOwned(xge3d_mesh *mesh,xge3d_mesh **out);
/* Release one managed mesh reference on its creator thread. Discard that
 * reference iff *consumed is true, even if final cleanup reports an error. */
XGE_API int xge3dMeshReleaseOwnerChecked(xge3d_mesh *mesh,bool *consumed);
/* Release one managed mesh reference without reporting consumption. Use
 * MeshReleaseOwnerChecked when recovery depends on whether it was consumed. */
XGE_API int xge3dMeshReleaseChecked(xge3d_mesh *mesh);
/* Retain the current CPU geometry of a managed mesh on its creator thread.
 * The arrays stay readable across mesh updates and release. The geometry has
 * its own CPU lifetime. It does not retain the mesh or its GPU resources. */
XGE_API int xge3dMeshAcquireGeometry(xge3d_mesh *mesh,xge3d_mesh_geometry **out);
/* Retain one CPU geometry reference. Wrong thread or reference count overflow
 * returns XGE_ERROR_INVALID_STATE without retaining. */
XGE_API int xge3dMeshGeometryAddRef(xge3d_mesh_geometry *geometry);
/* Drop one CPU geometry reference on its creator thread; a wrong-thread
 * call returns XGE_ERROR_INVALID_STATE without consuming the reference. */
XGE_API int xge3dMeshGeometryReleaseChecked(xge3d_mesh_geometry *geometry);
/* Borrow the immutable vertex array and its element count on the geometry's
 * creator thread. Keep a geometry reference alive while using the array. */
XGE_API int xge3dMeshGeometryVertices(const xge3d_mesh_geometry *geometry,
    const xge3d_vertex_t **data,size_t *count);
/* Both index accessors return empty for non-indexed geometry. On indexed
 * geometry, requesting the other width fails with XGE_ERROR_INVALID_ARGUMENT. */
XGE_API int xge3dMeshGeometryIndicesU16(const xge3d_mesh_geometry *geometry,
    const uint16_t **data,size_t *count);
/* Borrow 32-bit indices for the lifetime of the retained geometry. Returns
 * NULL/zero for non-indexed geometry, or XGE_ERROR_INVALID_ARGUMENT for U16. */
XGE_API int xge3dMeshGeometryIndicesU32(const xge3d_mesh_geometry *geometry,
    const uint32_t **data,size_t *count);
/* Return 16 or 32 for indexed geometry, 0 for non-indexed geometry, or an
 * error for a NULL handle or wrong thread. */
XGE_API int xge3dMeshGeometryIndexBits(const xge3d_mesh_geometry *geometry);
/* 用新描述替换网格 CPU 数据并使 GPU 上传状态失效。 */
XGE_API int xge3dMeshUpdate(xge3d_mesh *mesh, const xge3d_mesh_desc_t *desc);
/* Replace the geometry with copied vertices and 16-bit indices. A zero
 * index count selects non-indexed triangles. Failure leaves the mesh intact. */
XGE_API int xge3dMeshUpdateU16(xge3d_mesh *mesh,const xge3d_vertex_t *vertices,size_t vertex_count,
    const uint16_t *indices,size_t index_count);
/* Replace the geometry with copied vertices and 32-bit indices. As with
 * MeshUpdateU16, immutable meshes reject the update and failure leaves the
 * mesh intact. */
XGE_API int xge3dMeshUpdateU32(xge3d_mesh *mesh,const xge3d_vertex_t *vertices,size_t vertex_count,
    const uint32_t *indices,size_t index_count);
/* 释放一个网格引用，最终 GPU 释放须在所属上下文线程执行。 */
XGE_API void xge3dMeshFree(xge3d_mesh *mesh);
/* 为节点设置网格并由节点持有相应引用。 */
XGE_API int xge3dNodeSetMesh(xge3d_scene *scene, xge3d_node_t node, xge3d_mesh *mesh);
/* Static nodes only: copy/retain up to 3 additional meshes, with positive,
 * strictly increasing distances from the camera to the node origin. Base mesh
 * is level 0. Shadows use the same camera-selected level; bounds include all
 * levels and picking/NodeGetMesh use level 0. NULL,0 clears; SetMesh clears LOD. */
XGE_API int xge3dNodeSetLods(xge3d_scene *scene, xge3d_node_t node, const xge3d_lod_t *levels, size_t count);
#if XGE3D_ENABLE_TERRAIN
#define XGE3D_HEIGHT_U16 1
#define XGE3D_HEIGHT_F32 2
typedef struct xge3d_terrain_desc_t {
    const void *heights;size_t width,depth,stride; /* Samples/row bytes; 0 stride is packed. */
    int format;float cell_size,height_scale,height_offset;
    size_t chunk_cells;int lod_count;float lod_distances[3],skirt_depth;
    xge3d_material *material;
} xge3d_terrain_desc_t;
typedef struct xge3d_terrain_info_t {
    size_t width,depth,chunk_count;int lod_count;xge3d_aabb_t bounds; /* Surface; excludes skirts. */
} xge3d_terrain_info_t;
typedef struct xge3d_terrain_options_t {
    size_t width,depth,stride;
    int format;float cell_size,height_scale,height_offset;
    size_t chunk_cells;int lod_count;float lod_distances[3],skirt_depth;
} xge3d_terrain_options_t;
/* Start with packed F32 heights, unit cell size and height scale, and three
 * LODs in 32-cell chunks. Set width and depth before creating terrain. */
XGE_API xge3d_terrain_options_t xge3dTerrainOptionsDefault(void);
/* A counted height span and optional managed material. Generated meshes
 * retain independent graphics ownership and reject MeshUpdate. */
XGE_API int xge3dTerrainCreateOwned(const void *heights,size_t bytes,
    const xge3d_terrain_options_t *options,xge3d_material *material,xge3d_terrain **out);
/* Release managed terrain and its chunk and material references on its
 * creator thread. Discard the terrain iff *consumed is true. */
XGE_API int xge3dTerrainReleaseOwnerChecked(xge3d_terrain *terrain,bool *consumed);
/* Release managed terrain without reporting consumption. Use
 * TerrainReleaseOwnerChecked to tell whether the handle was consumed. */
XGE_API int xge3dTerrainReleaseChecked(xge3d_terrain *terrain);
/* Copy dimensions, chunk and LOD counts, and bounds excluding skirts. A
 * non-NULL output is zeroed on failure. */
XGE_API int xge3dTerrainInfoChecked(const xge3d_terrain *terrain,xge3d_terrain_info_t *out);
/* Retain a managed terrain's immutable mesh at a zero-based chunk and LOD
 * (0 is most detailed). The reference survives terrain release. */
XGE_API int xge3dTerrainChunkMeshOwned(const xge3d_terrain *terrain,size_t chunk,int lod,xge3d_mesh **out);
/* Copy the chunk center in terrain-local coordinates, with Y equal to zero.
 * A non-NULL output is zeroed on failure. */
XGE_API int xge3dTerrainChunkPosition(const xge3d_terrain *terrain,size_t chunk,xge3d_vec3_t *out);
/* 返回地形创建描述的默认值。 */
XGE_API xge3d_terrain_desc_t xge3dTerrainDefault(void);
/* Copy uint16/float height samples without an 8-bit conversion. Fixed chunks,
 * 1..4 levels and vertical skirts; no world streaming or game rules. */
XGE_API int xge3dTerrainCreate(const xge3d_terrain_desc_t *desc,xge3d_terrain **out);
/* 释放地形对象持有的网格和材质引用。 */
XGE_API void xge3dTerrainFree(xge3d_terrain *terrain);
/* 返回地形尺寸、分块、层级和边界信息。 */
XGE_API xge3d_terrain_info_t xge3dTerrainInfo(const xge3d_terrain *terrain);
/* Instance nodes retain all meshes/materials; TerrainFree may follow creation.
 * On failure no partial instance remains. Root is an ordinary scene node. */
XGE_API int xge3dTerrainInstantiate(xge3d_scene *scene,xge3d_terrain *terrain,xge3d_node_t parent,xge3d_node_t *out_root);
/* Borrow mesh and chunk position in terrain-local coordinates. */
XGE_API int xge3dTerrainChunkMesh(const xge3d_terrain *terrain,size_t chunk,int lod,
    const xge3d_mesh **out_mesh,xge3d_vec3_t *out_position);
/* Queries use terrain-local coordinates and an explicit mesh level (0 is the
 * detailed surface). Height interpolates actual triangles, not bilinearly;
 * ray queries include skirts. Rendered chunks can have different levels. */
XGE_API int xge3dTerrainSample(const xge3d_terrain *terrain,int lod,float x,float z,float *out_height,xge3d_vec3_t *out_normal);
/* 在指定地形 LOD 上执行局部空间射线检测。 */
XGE_API int xge3dTerrainRaycast(const xge3d_terrain *terrain,int lod,const xge3d_ray_t *ray,
    float max_distance,xge3d_hit_t *out_hit,size_t *out_chunk);
#endif
/* Materials retain their textures; nodes retain materials. Default initializes
 * glTF metallic/roughness factors and identity UV transforms. GetDesc borrows
 * texture pointers. Release all uploaded references on the context thread. */
XGE_API int xge3dTextureCreate(const xge3d_texture_desc_t *desc, xge3d_texture **out);
/* Managed straight-alpha RGBA8 texture. Copies exactly width*height*4 bytes.
 * The final reference releases the engine lease, including renderer references. */
XGE_API int xge3dTextureCreateRGBAOwned(int width,int height,const void *pixels,size_t bytes,
    int srgb,const xge3d_sampler_t *sampler,xge3d_texture **out);
/* Copies the straight RGBA8 image, respecting its row stride. The caller
 * keeps the image alive only for this call. NULL selects the default sampler. */
XGE_API int xge3dTextureCreateFromImageOwned(const xge_image_t *image,int srgb,
    const xge3d_sampler_t *sampler,xge3d_texture **out);
/* Retain the same texture as a managed reference, promoting a legacy
 * texture on success. Pixel data is shared, not copied. */
XGE_API int xge3dTextureShareOwned(xge3d_texture *texture,xge3d_texture **out);
/* Bounds the last row by bytes. A stride of zero uses tightly packed RGBA8. */
XGE_API int xge3dTextureUpdateRGBA(xge3d_texture *texture,int x,int y,int width,int height,
    const void *pixels,size_t bytes,int stride);
/* Release one managed texture reference on its creator thread. Discard that
 * reference iff *consumed is true, even if final cleanup reports an error. */
XGE_API int xge3dTextureReleaseOwnerChecked(xge3d_texture *texture,bool *consumed);
/* Release one managed texture reference without reporting consumption.
 * TextureReleaseOwnerChecked distinguishes rejected release from cleanup. */
XGE_API int xge3dTextureReleaseChecked(xge3d_texture *texture);
/* 释放一个 3D 纹理引用。 */
XGE_API void xge3dTextureFree(xge3d_texture *texture);
/* 返回符合 glTF 金属度/粗糙度工作流的默认材质描述。 */
XGE_API xge3d_material_desc_t xge3dMaterialDefault(void);
/* 按描述创建材质并持有其中的纹理引用。 */
XGE_API int xge3dMaterialCreate(const xge3d_material_desc_t *desc, xge3d_material **out);
/* Managed material, on the graphics creator thread. NULL selects defaults.
 * Maps and shaders retain independent native references. */
XGE_API xge3d_material_params_t xge3dMaterialParamsDefault(void);
/* Return the identity UV transform on coordinate set 0. */
XGE_API xge3d_texture_mapping_t xge3dTextureMappingDefault(void);
/* Return default metallic/roughness parameters and identity UV mappings for
 * every texture slot. The settings contain no texture references. */
XGE_API xge3d_material_settings_t xge3dMaterialSettingsDefault(void);
/* Create a managed material with copied parameters and empty texture slots.
 * NULL params selects defaults; failure clears *out. */
XGE_API int xge3dMaterialCreateOwned(const xge3d_material_params_t *params,xge3d_material **out);
/* Create a managed material from a non-NULL state. Copies settings and
 * retains each supplied texture; failure clears *out. */
XGE_API int xge3dMaterialCreateStateOwned(const xge3d_material_state_t *state,xge3d_material **out);
/* Replaces all factors, mappings and texture slots as one transaction.
 * A NULL texture clears its slot. Failure leaves the prior state in place.
 * Returns UNSUPPORTED when dynamic material updates are disabled. */
XGE_API int xge3dMaterialSetState(xge3d_material *material,const xge3d_material_state_t *state);
/* Copy the current parameters and mappings by value, without acquiring or
 * exposing any texture references. */
XGE_API int xge3dMaterialGetSettings(const xge3d_material *material,xge3d_material_settings_t *out);
/* Retain the same material as a managed reference, promoting a legacy
 * material on success. Subsequent updates are visible through either handle. */
XGE_API int xge3dMaterialShareOwned(xge3d_material *material,xge3d_material **out);
/* Release one managed material reference on its creator thread. Discard it
 * iff *consumed is true. The last reference drops the retained maps and shader. */
XGE_API int xge3dMaterialReleaseOwnerChecked(xge3d_material *material,bool *consumed);
/* Release one managed material reference without reporting consumption.
 * Use MaterialReleaseOwnerChecked to determine whether an error consumed it. */
XGE_API int xge3dMaterialReleaseChecked(xge3d_material *material);
/* Copy the numeric material parameters only, without changing mappings or
 * retaining texture references. Failure leaves *out unchanged. */
XGE_API int xge3dMaterialGetParams(const xge3d_material *material,xge3d_material_params_t *out);
/* Validate and replace the numeric parameters without changing maps or the
 * shader. NULL parameters and updates to immutable materials are rejected. */
XGE_API int xge3dMaterialSetParams(xge3d_material *material,const xge3d_material_params_t *params);
/* Copy one slot's UV mapping, even if the slot has no texture. An invalid
 * slot leaves *out unchanged. */
XGE_API int xge3dMaterialGetMapping(const xge3d_material *material,int slot,xge3d_texture_mapping_t *out);
/* Replace one slot, retaining the new texture and dropping the old one.
 * NULL texture clears the slot; NULL mapping selects the identity UV mapping. */
XGE_API int xge3dMaterialSetMap(xge3d_material *material,int slot,xge3d_texture *texture,
    const xge3d_texture_mapping_t *mapping);
/* Acquire a managed reference to the slot's texture, independent of the
 * material's lifetime. An empty slot returns XGE_OK with *out set to NULL. */
XGE_API int xge3dMaterialMapTextureOwned(const xge3d_material *material,int slot,xge3d_texture **out);
/* 释放一个材质引用。 */
XGE_API void xge3dMaterialFree(xge3d_material *material);
/* 读取材质描述，其中纹理指针为借用引用。 */
XGE_API int xge3dMaterialGetDesc(const xge3d_material *material, xge3d_material_desc_t *out);
/* Capture material settings and all texture references on the calling thread.
 * Texture contents remain shared; each acquired texture has its own lifetime. */
XGE_API int xge3dMaterialCaptureOwned(const xge3d_material *material,xge3d_material_snapshot **out);
/* Copy captured parameters and mappings on the snapshot's creating thread.
 * Later changes to the source material do not affect these settings. */
XGE_API int xge3dMaterialSnapshotGetSettings(const xge3d_material_snapshot *snapshot,xge3d_material_settings_t *out);
/* Acquire an independent managed reference to the captured texture. An
 * empty slot returns XGE_OK with *out set to NULL. Pixels are still shared. */
XGE_API int xge3dMaterialSnapshotMapTextureOwned(const xge3d_material_snapshot *snapshot,int slot,xge3d_texture **out);
/* Release the snapshot and its retained textures on its creating thread.
 * If any texture cannot be released, the snapshot stays intact. Discard it
 * iff *consumed is true, even if final cleanup reports an error. */
XGE_API int xge3dMaterialSnapshotReleaseOwnerChecked(xge3d_material_snapshot *snapshot,bool *consumed);
/* Release the snapshot without reporting consumption. Use
 * MaterialSnapshotReleaseOwnerChecked to distinguish rejection from cleanup. */
XGE_API int xge3dMaterialSnapshotReleaseChecked(xge3d_material_snapshot *snapshot);
/* 为节点设置材质并由节点持有相应引用。 */
XGE_API int xge3dNodeSetMaterial(xge3d_scene *scene, xge3d_node_t node, xge3d_material *material);
/* Acquire a managed reference to the node's explicitly assigned material.
 * An unassigned node returns XGE_OK with *out set to NULL, not a default. */
XGE_API int xge3dNodeGetMaterialOwned(xge3d_scene *scene,xge3d_node_t node,xge3d_material **out);
/* Apply to mesh nodes under root, including imported multi-primitive children.
 * Unrelated scene nodes are unchanged. Validation/allocation failure publishes
 * no changes; NULL assigns the default material to the selected mesh nodes,
 * rather than restoring the imported model's original material. */
XGE_API int xge3dNodeSetMaterialTree(xge3d_scene *scene,xge3d_node_t root,xge3d_material *material);
/* 设置节点绘制时乘入材质的 RGBA 颜色。 */
XGE_API int xge3dNodeSetColor(xge3d_scene *scene, xge3d_node_t node, const float rgba[4]);
/* Copies all faces on the CPU; first render uploads once. Release uploaded
 * environments on their context thread before xgeUnit. */
XGE_API int xge3dEnvironmentCreate(const xge3d_environment_desc_t *desc, xge3d_environment **out);
/* Both managed constructors copy six RGBA8 faces in native cube order. The
 * packed form takes exactly edge*edge*4*6 bytes, without row padding. */
XGE_API int xge3dEnvironmentCreateImagesOwned(xge_image_t *const *faces,size_t count,int srgb,
    xge3d_environment **out);
/* Copy six tightly packed RGBA8 square faces in +X,-X,+Y,-Y,+Z,-Z order
 * into a managed environment. Requires exactly edge*edge*4*6 bytes. */
XGE_API int xge3dEnvironmentCreateRGBAOwned(int edge,const void *pixels,size_t bytes,int srgb,
    xge3d_environment **out);
/* Retain the same environment as a managed reference, promoting a legacy
 * environment on success. Sky and lighting data are shared, not copied. */
XGE_API int xge3dEnvironmentShareOwned(xge3d_environment *environment,xge3d_environment **out);
/* Release one managed environment reference on its creator thread. Discard
 * that reference iff *consumed is true, regardless of the cleanup status. */
XGE_API int xge3dEnvironmentReleaseOwnerChecked(xge3d_environment *environment,bool *consumed);
/* Release one managed environment reference without reporting consumption.
 * Use EnvironmentReleaseOwnerChecked to determine whether it was consumed. */
XGE_API int xge3dEnvironmentReleaseChecked(xge3d_environment *environment);
/* 释放环境贴图及其 GPU 资源。 */
XGE_API void xge3dEnvironmentFree(xge3d_environment *environment);
#if XGE3D_ENABLE_IBL
/* Copies precomputed LDR data transactionally. NULL removes IBL. Uploaded data
 * can only be replaced on the owning context thread. Sky faces stay intact. */
XGE_API int xge3dEnvironmentSetIBL(xge3d_environment *environment, const xge3d_ibl_desc_t *desc);
#endif
/* Precomputed linear RGBA8. Prefiltered faces are grouped by mip, largest
 * level first, and must end with 1x1 faces. Replacement is transactional. */
XGE_API int xge3dEnvironmentSetIBLImages(xge3d_environment *environment,
    xge_image_t *const *irradiance,size_t irradiance_count,
    xge_image_t *const *prefiltered,size_t prefiltered_count,const xge_image_t *brdf);
/* Copy tightly packed linear RGBA8: six irradiance faces, a complete
 * power-of-two prefiltered mip chain (six faces per level, largest first),
 * and a BRDF lookup image. Spans must match exactly; failure preserves prior
 * lighting. Returns XGE_ERROR_UNSUPPORTED when IBL is disabled. */
XGE_API int xge3dEnvironmentSetIBLRGBA(xge3d_environment *environment,
    int irradiance_edge,const void *irradiance,size_t irradiance_bytes,
    int prefiltered_edge,const void *prefiltered,size_t prefiltered_bytes,
    int brdf_width,int brdf_height,const void *brdf,size_t brdf_bytes);
/* Remove image-based lighting without changing the sky cube. Returns
 * XGE_ERROR_UNSUPPORTED when IBL is disabled. */
XGE_API int xge3dEnvironmentClearIBL(xge3d_environment *environment);
/* Renderer/targets require the active context. All GPU objects must be freed
 * before context destruction. Existing targets remain valid if resize fails. */
XGE_API int xge3dRendererCreate(xge3d_renderer **out);
/* Managed renderer that keeps the creator's graphics context alive. */
XGE_API int xge3dRendererCreateOwned(xge3d_renderer **out);
/* Release a managed renderer on its creator thread. Once *consumed is
 * true the renderer is gone, even if graphics owner cleanup fails. */
XGE_API int xge3dRendererReleaseOwnerChecked(xge3d_renderer *renderer,bool *consumed);
/* Release a managed renderer without reporting consumption. Use
 * RendererReleaseOwnerChecked to distinguish refusal from cleanup failure. */
XGE_API int xge3dRendererReleaseChecked(xge3d_renderer *renderer);
/* 释放 3D 渲染器及其内部 GPU 资源。 */
XGE_API void xge3dRendererFree(xge3d_renderer *renderer);
/* 创建指定像素尺寸的离屏 3D 渲染目标。 */
XGE_API int xge3dTargetCreate(int width, int height, xge3d_target **out);
/* Managed target keeps the graphics context alive through its final native
 * reference, including any texture view published from it. */
XGE_API int xge3dTargetCreateOwned(int width,int height,xge3d_target **out);
/* Release one managed target reference on its creator thread. Discard it
 * iff *consumed. Live texture views keep the target alive independently. */
XGE_API int xge3dTargetReleaseOwnerChecked(xge3d_target *target,bool *consumed);
/* Release a managed target reference without reporting consumption. Use
 * TargetReleaseOwnerChecked if recovery depends on retaining the reference. */
XGE_API int xge3dTargetReleaseChecked(xge3d_target *target);
/* Write both current pixel dimensions. Managed targets require the
 * creator thread; neither output may be NULL. */
XGE_API int xge3dTargetSize(const xge3d_target *target,int *width,int *height);
/* With dynamic 3D textures enabled, a sampled color view pins the same
 * managed target and follows resize. Otherwise returns XGE_ERROR_UNSUPPORTED. */
XGE_API int xge3dTextureFromTargetOwned(xge3d_target *target,xge3d_texture **out);
/* 调整离屏目标尺寸，失败时保留原目标。 */
XGE_API int xge3dTargetResize(xge3d_target *target, int width, int height);
/* 释放离屏 3D 渲染目标。 */
XGE_API void xge3dTargetFree(xge3d_target *target);
/* Borrowed texture: do not modify/free it; valid until resize or target free. */
XGE_API const xge_texture_t *xge3dTargetTexture(const xge3d_target *target);
/* Top-down display-encoded premultiplied RGBA8. stride >= width*4 and storage
 * >= stride*height. Use XGE_IMAGE_PREMULTIPLIED when encoding a PNG. */
XGE_API int xge3dTargetReadPixels(xge3d_target *target, void *rgba, size_t size, int stride);
/* 使用给定相机、目标和环境描述渲染场景并可返回统计。 */
XGE_API int xge3dRender(xge3d_renderer *renderer, xge3d_scene *scene,
    const xge3d_render_desc_t *desc, xge3d_render_stats_t *stats);
/* Return options that clear color to transparent black and clear depth.
 * Effective exposure is 1; shadows, fog and IBL are disabled. */
XGE_API xge3d_frame_options_t xge3dFrameOptionsDefault(void);
/* Render with required options to target or, if NULL, the current viewport.
 * Positive IBL intensity requires an environment with IBL data. Requesting
 * a compiled-out shadow, fog or IBL feature returns XGE_ERROR_UNSUPPORTED. */
XGE_API int xge3dRenderFrameConfigured(xge3d_renderer *renderer,xge3d_scene *scene,
    const xge3d_camera_t *camera,const xge3d_frame_options_t *options,
    xge3d_target *target,xge3d_environment *environment,xge3d_render_stats_t *stats);
/* Draw to the active viewport with flat frame options. Extended target,
 * atmosphere and lighting inputs are supplied by xge3dRender. */
XGE_API int xge3dRenderFrame(xge3d_renderer *renderer,xge3d_scene *scene,
    const xge3d_camera_t *camera,const float clear_color[4],uint32_t clear_flags,
    float exposure,xge3d_render_stats_t *stats);
/* Render to a required offscreen target. NULL clear_color selects zero
 * RGBA; a NULL target is invalid and zeroes stats if supplied. */
XGE_API int xge3dRenderFrameTo(xge3d_renderer *renderer,xge3d_scene *scene,
    const xge3d_camera_t *camera,xge3d_target *target,const float clear_color[4],
    uint32_t clear_flags,float exposure,xge3d_render_stats_t *stats);
#if XGE3D_ENABLE_FXAA
#define XGE3D_AA_NONE 0
#define XGE3D_AA_FXAA 1
/* Default NONE. FXAA filters the final 3D image only, before later 2D/UI draws.
 * Geometry draw statistics exclude the compositor's fullscreen passes. */
XGE_API int xge3dRendererSetAntialiasing(xge3d_renderer *renderer, int mode);
#endif
#if XGE3D_ENABLE_TONEMAP || XGE3D_ENABLE_COLOR_GRADING
#define XGE3D_TONEMAP_NONE 0
#if XGE3D_ENABLE_TONEMAP
#define XGE3D_TONEMAP_REINHARD 1
#define XGE3D_TONEMAP_ACES 2
#endif
typedef struct xge3d_color_settings_t {
    uint32_t size;
    int tone_mapping;
    float saturation, contrast; /* [0,4], identity 1; linear contrast pivot .18. */
    xge3d_vec3_t gain; /* Linear RGB multipliers [0,16], identity (1,1,1). */
} xge3d_color_settings_t;
/* Useful opt-in preset: ACES if compiled, identity grading. Renderer defaults
 * to all effects off. Existing render_desc.exposure remains the exposure. */
XGE_API xge3d_color_settings_t xge3dColorDefault(void);
/* Copies settings; NULL resets. Grading precedes tone mapping and sRGB output,
 * in the existing final pass. Trimmed features require identity values or
 * return UNSUPPORTED. Enabled color/bloom requires CLEAR_COLOR per Render to
 * avoid reprocessing an already display-mapped image. Draw UI afterwards.
 * Call setters on the renderer's context thread. */
XGE_API int xge3dRendererSetColor(xge3d_renderer *renderer,const xge3d_color_settings_t *settings);
#endif
#if XGE3D_ENABLE_BLOOM
typedef struct xge3d_bloom_settings_t {
    uint32_t size;
    float strength, threshold, knee; /* [0,4], [0,64], [0,64]; zero strength disables. */
    int levels; /* 1..6, starting at half resolution, truncated at 1x1. */
} xge3d_bloom_settings_t;
typedef struct xge3d_bloom_info_t {
    uint32_t size, levels, passes; /* Allocated levels; passes in the last Render attempt. */
    uint64_t storage_bytes; /* RGBA16F textures only; excludes driver/program overhead. */
} xge3d_bloom_info_t;
/* Return an opt-in four-level bloom preset (strength .08, threshold 1,
 * knee .5). A new renderer has bloom disabled. */
XGE_API xge3d_bloom_settings_t xge3dBloomDefault(void);
/* Copies settings. Default off; textures and shader are lazy. NULL/strength=0
 * skips bloom passes and immediately releases its textures (program is cached).
 * Bloom is added before grading/tone mapping; transparent glow extends alpha
 * coverage while preserving the display-premultiplied public output contract. */
XGE_API int xge3dRendererSetBloom(xge3d_renderer *renderer,const xge3d_bloom_settings_t *settings);
/* Set out->size to sizeof(*out) before querying allocated bloom levels,
 * texture bytes and pass count for the last render attempt. */
XGE_API int xge3dRendererBloomInfo(const xge3d_renderer *renderer,xge3d_bloom_info_t *out);
#endif
#if XGE3D_ENABLE_HEIGHT_FOG
typedef struct xge3d_height_fog_settings_t {
    uint32_t size;
    xge3d_vec3_t color; /* Nonnegative finite linear RGB, before exposure. */
    double height; /* Global Y in metres, independent of SceneSetOrigin. */
    float density, falloff, max_opacity; /* [0,1000] per metre, [0,1000], [0,1]. */
} xge3d_height_fog_settings_t;
/* Return a height fog preset at global Y = 0 with density .02 per metre,
 * falloff .2 and maximum opacity .95. */
XGE_API xge3d_height_fog_settings_t xge3dHeightFogDefault(void);
/* Copies settings; NULL/density=0/max_opacity=0 disables. Integrates exponential
 * height density along the view ray without ray marching or auxiliary buffers.
 * Applies to geometry after distance fog, before exposure; sky is unchanged. */
XGE_API int xge3dRendererSetHeightFog(xge3d_renderer *renderer,const xge3d_height_fog_settings_t *settings);
#endif
#if XGE3D_ENABLE_MODEL
typedef struct xge3d_model_info_t {
    size_t node_count, primitive_count, material_count, animation_count, skin_count;
    size_t truncated_weight_vertices;
} xge3d_model_info_t;
/* glTF 2.0/GLB, loaded through xgeResource; memory input is copied. base_uri is
 * the logical model filename used to resolve relative buffers and images.
 * Instances retain the model and shared meshes. Failure clears output and
 * publishes no partial instance. Unknown required extensions return unsupported. */
XGE_API int xge3dModelLoad(const char *uri, xge3d_model **out);
/* 从已复制的内存数据加载 glTF/GLB 模型。 */
XGE_API int xge3dModelLoadMemory(const void *data, size_t size, const char *base_uri, xge3d_model **out);
/* 释放一个模型引用及其不再共享的资源。 */
XGE_API void xge3dModelFree(xge3d_model *model);
/* Consume one owned model reference on the graphics thread. Shared models
 * simply release that reference and return a NULL token. An exclusive model
 * becomes unavailable for new instances/borrows and is transferred to token.
 * Step releases ownership of shared resources and detaches exclusive GPU
 * objects in bounded record groups; it retains CPU payload for later cleanup.
 * A driver call cannot be preempted. Zero operations makes no progress.
 * Once complete, Free may run on a CPU worker (source-provider destructors
 * must support that thread). Free of an incomplete token is synchronous and
 * restricted to its creating graphics thread, for final shutdown only. */
typedef struct xge3d_model_retirement xge3d_model_retirement;
typedef struct xge3d_release_budget_t {size_t operations;uint64_t microseconds;} xge3d_release_budget_t;
typedef struct xge3d_retirement_info_t {uint32_t size;size_t operations,total_operations;int completed;} xge3d_retirement_info_t;
/* 将一个独占模型引用转移到可分步回收的令牌。 */
XGE_API int xge3dModelRetireBegin(xge3d_model **owned,xge3d_model_retirement **out);
/* Starts retirement of an exclusively owned managed model and gives the
 * token its own native reference. The original view remains closeable.
 * Additional model owners make this operation return BUSY. */
XGE_API int xge3dModelRetireBeginOwned(xge3d_model *model,xge3d_model_retirement **out);
/* 按操作数和软时间预算推进模型资源回收。 */
XGE_API int xge3dModelRetireStep(xge3d_model_retirement *token,const xge3d_release_budget_t *budget,int *completed);
/* 查询模型回收令牌的进度。 */
XGE_API int xge3dModelRetireInfo(const xge3d_model_retirement *token,xge3d_retirement_info_t *out);
/* 释放回收令牌；未完成令牌会同步完成剩余清理。 */
XGE_API int xge3dModelRetireFree(xge3d_model_retirement *token);
/* Release a managed retirement token and its model reference on the model's
 * creator thread, even after completion. Discard the token iff *consumed. */
XGE_API int xge3dModelRetireReleaseOwnerChecked(xge3d_model_retirement *token,bool *consumed);
/* 返回模型的节点、图元、材质、动画与蒙皮信息。 */
XGE_API xge3d_model_info_t xge3dModelInfo(const xge3d_model *model);
/* Copy the model counts to *out. A retiring model or a managed model
 * accessed off its creator thread returns XGE_ERROR_INVALID_STATE. */
XGE_API int xge3dModelInfoChecked(const xge3d_model *model,xge3d_model_info_t *out);
/* Borrowed material; valid while the model or its instance remains alive. */
XGE_API const xge3d_material *xge3dModelMaterial(const xge3d_model *model, size_t index);
/* Retain a material from a managed model on its creator thread. An index
 * outside the source material array returns XGE_OK with *out NULL. */
XGE_API int xge3dModelMaterialOwned(const xge3d_model *model,size_t index,xge3d_material **out);
/* 借用指定源节点的 UTF-8 名称。 */
XGE_API const char *xge3dModelNodeName(const xge3d_model *model, size_t index);
/* Borrow the UTF-8 name from a live, non-retiring model. An unnamed or
 * out-of-range source node returns XGE_OK with *out NULL. */
XGE_API int xge3dModelNodeNameChecked(const xge3d_model *model,size_t index,const char **out);
#if XGE3D_ENABLE_ANIMATION
/* SIZE_MAX for invalid indices; result is a source node index. */
XGE_API size_t xge3dModelSkinJointNode(const xge3d_model *model, size_t skin, size_t joint);
#endif
/* 将模型完整实例化到场景指定父节点下。 */
XGE_API int xge3dModelInstantiate(xge3d_scene *scene, xge3d_model *model,
    xge3d_node_t parent, xge3d_node_t *out_root);
/* Source node indices are stable and correspond to ModelInfo/ModelNodeName.
 * Nodes outside the selected glTF scene return not found. */
XGE_API int xge3dModelInstanceNode(xge3d_scene *scene, xge3d_node_t root,
    size_t source_index, xge3d_node_t *out);
#if XGE3D_ENABLE_ASYNC
#define XGE3D_LOADER_RESOURCE_PROVIDERS 1u
typedef struct xge3d_loader_desc_t { size_t max_requests;uint32_t flags; } xge3d_loader_desc_t;
typedef struct xge3d_request_t { uint64_t slot,loader; } xge3d_request_t;
typedef enum xge3d_request_state_t {
    XGE3D_REQUEST_QUEUED,XGE3D_REQUEST_LOADING,XGE3D_REQUEST_CPU_READY,
    XGE3D_REQUEST_UPLOADING,XGE3D_REQUEST_READY,XGE3D_REQUEST_FAILED,XGE3D_REQUEST_CANCELLED
} xge3d_request_state_t;
typedef struct xge3d_request_info_t {
    xge3d_request_state_t state;int result,pending_cleanup;uint64_t uploaded_bytes,total_bytes;
} xge3d_request_info_t;
typedef struct xge3d_upload_budget_t { uint64_t bytes,microseconds;uint32_t operations; } xge3d_upload_budget_t;
typedef struct xge3d_upload_stats_t {
    uint64_t upload_bytes,min_next_bytes;uint32_t operations,completed,failed;
} xge3d_upload_stats_t;
/* Context-thread prewarming of an independently created material texture.
 * Uploads whole RGBA pixels in bounded chunks; allocation and mip generation
 * each count as an operation. bytes counts transferred base-level pixels.
 * completed==1 permits rendering; do not publish a partially prepared texture
 * to a material/node. Zero budgets make no progress; an already ready texture
 * reports completion without another upload. microseconds is a soft limit
 * checked between GL operations, not a preemption of a driver call.
 * Saves/restores GL bindings and unpack state, including pixel-unpack buffers. */
XGE_API int xge3dTexturePrepare(xge3d_texture *texture,const xge3d_upload_budget_t *budget,
    xge3d_upload_stats_t *out_stats);
/* Prewarm a CPU-created mesh on its GPU owner thread. Storage allocation and
 * each partial transfer count as operations; bytes counts transferred payload.
 * Zero budgets do nothing. Only publish after completed==1; rendering a partial
 * mesh fails instead of drawing uninitialized storage. Bindings are restored.
 * CPU data stays immutable; MeshUpdate replaces any pending preparation. */
XGE_API int xge3dMeshPrepare(xge3d_mesh *mesh,const xge3d_upload_budget_t *budget,
    xge3d_upload_stats_t *out_stats);
/* One xrt CPU worker per loader; 0 max_requests selects 64 (max 1024).
 * Capacity includes cancelled jobs until their CPU cleanup ends. URI is copied.
 * All public loader calls use its creating thread. Default IO is plain files
 * and file://. RESOURCE_PROVIDERS opts into xgeResource callbacks on the worker:
 * callbacks and their user data must be thread-safe, and registration stays
 * unchanged until pending CPU work ends. Provider user data must outlive models. */
XGE_API int xge3dLoaderCreate(const xge3d_loader_desc_t *desc,xge3d_loader **out);
/* Cancel all, wait for the CPU worker and release private resources. Free may
 * wait for indivisible file/provider reads; call before destroying the context. */
XGE_API int xge3dLoaderFree(xge3d_loader *loader);
/* Managed loaders hold a graphics lease. Their worker detaches legacy provider
 * buffers before decoding, and Take transfers a managed model. Closing on a
 * different thread or with a different active GPU context leaves the loader
 * intact for retry. Provider reads must still be safe on the worker. */
XGE_API int xge3dLoaderCreateOwned(const xge3d_loader_desc_t *desc,xge3d_loader **out);
/* Cancel requests and join the managed loader's worker on the owner thread.
 * Discard the loader iff *consumed, even if graphics owner cleanup fails. */
XGE_API int xge3dLoaderReleaseOwnerChecked(xge3d_loader *loader,bool *consumed);
/* 提交异步 3D 模型加载请求并返回请求句柄。 */
XGE_API int xge3dLoaderRequest(xge3d_loader *loader,const char *uri,xge3d_request_t *out_request);
/* 查询异步加载请求的阶段、错误与上传进度。 */
XGE_API int xge3dLoaderStatus(xge3d_loader *loader,xge3d_request_t request,xge3d_request_info_t *out_info);
/* Pump on the GPU context thread: hard byte/operation caps, soft time limit
 * checked between operations. 0 bytes pauses uploads; 0 operations pauses all
 * GPU work. Cancelled models retire within the operation/time budget even
 * when bytes is 0. 0 time disables the clock limit. Large buffers/textures upload in pieces. A texture
 * pixel needs >=4 bytes, reported through min_next_bytes when blocked. Bytes
 * count transferred pixels/vertices/indices, not storage or generated mip data.
 * A job failure appears in Status and out_stats.failed; other jobs can proceed.
 * Models with no GPU resources can become READY without a context. */
XGE_API int xge3dLoaderPump(xge3d_loader *loader,const xge3d_upload_budget_t *budget,xge3d_upload_stats_t *out_stats);
/* Cancel is idempotent and prevents publication immediately. Pump retires GPU
 * partial uploads on the owner; the worker reclaims CPU payload outside locks.
 * Continue pumping (bytes may be 0), or Free at final shutdown. Release also
 * invalidates the handle, so stale results cannot reach a reused slot. */
XGE_API int xge3dLoaderCancel(xge3d_loader *loader,xge3d_request_t request);
/* 释放已完成、失败或取消的加载请求槽位。 */
XGE_API int xge3dLoaderRelease(xge3d_loader *loader,xge3d_request_t request);
/* Only READY can transfer a complete model. Success invalidates the request;
 * caller owns the model and may instantiate it. Failure clears output. */
XGE_API int xge3dLoaderTake(xge3d_loader *loader,xge3d_request_t request,xge3d_model **out_model);
#endif
#if XGE3D_ENABLE_ANIMATION
typedef struct xge3d_clip_info_t { const char *name; float duration; size_t track_count, node_count; } xge3d_clip_info_t;
typedef struct xge3d_bone_binding_t { size_t source, target; } xge3d_bone_binding_t;
typedef struct xge3d_animation_layer_t {
    float time, speed, weight;
    int loop;
    const float *mask; size_t mask_count; /* Target source-node order; NULL=all 1. */
    const xge3d_bone_binding_t *bindings; size_t binding_count;
} xge3d_animation_layer_t;
typedef struct xge3d_animation_event_t { int layer;uint32_t id;float time; } xge3d_animation_event_t;
typedef struct xge3d_root_motion_t { xge3d_vec3_t translation;xge3d_quat_t rotation; } xge3d_root_motion_t;
#define XGE3D_ROOT_X 1u
#define XGE3D_ROOT_Y 2u
#define XGE3D_ROOT_Z 4u
#define XGE3D_ROOT_ROTATION 8u
/* Clips retain source data, including independent motion-only glTF files.
 * Animator borrows scene; free it before destroying scene. Up to eight layers
 * blend TRS against the asset rest pose. Different source rigs require offline
 * retargeting; runtime name/index binding does not adjust bone lengths or axes. */
XGE_API int xge3dClipFromModel(xge3d_model *model, size_t animation, xge3d_clip **out);
/* 从资源 URI 中加载指定索引的动画剪辑。 */
XGE_API int xge3dClipLoad(const char *uri, size_t animation, xge3d_clip **out);
/* 释放一个动画剪辑引用。 */
XGE_API void xge3dClipFree(xge3d_clip *clip);
/* 返回动画剪辑时长、轨道与源节点信息。 */
XGE_API xge3d_clip_info_t xge3dClipInfo(const xge3d_clip *clip);
/* 借用剪辑指定源节点的 UTF-8 名称。 */
XGE_API const char *xge3dClipNodeName(const xge3d_clip *clip, size_t source_node);
/* Managed clips retain a managed model and use its creating thread. */
XGE_API int xge3dClipFromModelOwned(xge3d_model *model,size_t animation,xge3d_clip **out);
/* Retain the same managed clip on its creator thread. Release the new
 * reference independently; failure leaves *out NULL. */
XGE_API int xge3dClipShareOwned(xge3d_clip *clip,xge3d_clip **out);
/* Release one managed clip reference. A wrong-thread call leaves *consumed
 * false; the final release also drops the clip's model reference. */
XGE_API int xge3dClipReleaseOwnerChecked(xge3d_clip *clip,bool *consumed);
/* Release one managed clip reference on its creator thread without
 * reporting consumption. Layer references keep the clip alive. */
XGE_API int xge3dClipReleaseChecked(xge3d_clip *clip);
/* Read duration, track and source node counts and a name borrowed from
 * the clip's model. Failure zeroes a supplied output. */
XGE_API int xge3dClipInfoChecked(const xge3d_clip *clip,xge3d_clip_info_t *out);
/* Borrow a source node name from the clip's model. Unnamed and out-of-range
 * nodes both return XGE_OK with *out NULL. */
XGE_API int xge3dClipNodeNameChecked(const xge3d_clip *clip,size_t source_node,const char **out);
/* 为场景中的模型根节点创建动画器。 */
XGE_API int xge3dAnimatorCreate(xge3d_scene *scene, xge3d_node_t model_root, xge3d_animator **out);
/* 释放动画器及其剪辑引用，场景仍由调用方持有。 */
XGE_API void xge3dAnimatorFree(xge3d_animator *animator);
/* Managed animators retain the scene, its model and all clips used by layers
 * and transitions. The model-root handle remains generation checked. */
XGE_API int xge3dAnimatorCreateOwned(xge3d_scene *scene,xge3d_node_t model_root,xge3d_animator **out);
/* Close a managed animator on its creator thread. If the scene reference
 * cannot be released, *consumed stays false and the animator is retained. */
XGE_API int xge3dAnimatorReleaseOwnerChecked(xge3d_animator *animator,bool *consumed);
/* Release a managed animator and its layer and transition references. Use
 * AnimatorReleaseOwnerChecked to check consumption on error. */
XGE_API int xge3dAnimatorReleaseChecked(xge3d_animator *animator);
/* 返回动画层的默认播放和混合设置。 */
XGE_API xge3d_animation_layer_t xge3dAnimationLayerDefault(void);
/* NULL clears a layer. Failed binding preserves the old layer. Automatic
 * binding uses unique names, or source indices for clips from the same model. */
XGE_API int xge3dAnimatorSetLayer(xge3d_animator *animator, int layer, xge3d_clip *clip, const xge3d_animation_layer_t *desc);
/* 设置动画层混合权重。 */
XGE_API int xge3dAnimatorSetLayerWeight(xge3d_animator *animator, int layer, float weight);
/* 返回动画层当前剪辑时间。 */
XGE_API float xge3dAnimatorLayerTime(const xge3d_animator *animator, int layer);
typedef struct xge3d_playback_info_t {
    uint32_t size;
    float time,duration,speed,weight,target_weight,fade_remaining;
    int active,paused,finished,loop,mode,transitioning,stopping;
} xge3d_playback_info_t;
/* Cross-fades a layer, retaining clips and copying bindings/masks. Zero seconds
 * replaces immediately. NULL clip fades to zero, then clears the layer. Normal
 * transitions advance both clips; interruption freezes their current blend as
 * a bounded source snapshot. Only the incoming clip emits new events.
 * Global/per-layer pause freezes both playback and real-time fade clocks. */
XGE_API int xge3dAnimatorPlay(xge3d_animator *animator,int layer,xge3d_clip *clip,
    const xge3d_animation_layer_t *desc,float fade_seconds);
typedef struct xge3d_animation_options_t { float time,speed,weight;int loop; } xge3d_animation_options_t;
/* Write looping playback from time zero at unit speed and weight. NULL
 * is a no-op. */
XGE_API void xge3dAnimationOptionsDefaultInto(xge3d_animation_options_t *out);
/* Independently sized, synchronous mask and retargeting inputs. */
XGE_API int xge3dAnimatorPlayArrays(xge3d_animator *animator,int layer,xge3d_clip *clip,
    const xge3d_animation_options_t *options,float fade_seconds,const float *mask,size_t mask_count,
    const xge3d_bone_binding_t *bindings,size_t binding_count);
/* Reusable value settings. The animator copies the optional mask and bindings
 * before returning and retains the incoming clip on success. */
XGE_API int xge3dAnimatorPlayConfigured(xge3d_animator *animator,int layer,xge3d_clip *clip,
    const xge3d_animation_options_t *options,float fade_seconds,const float *mask,size_t mask_count,
    const xge3d_bone_binding_t *bindings,size_t binding_count);
/* Fade gain without changing the clip. Zero weight still advances/emits events,
 * as SetLayerWeight does; use Play(NULL) to stop/release after a fade. */
XGE_API int xge3dAnimatorFadeLayer(xge3d_animator *animator,int layer,float weight,float seconds);
/* Set global pause (1) or resume (0) for playback and fades. Per-layer
 * pause flags are preserved. */
XGE_API int xge3dAnimatorSetPaused(xge3d_animator *animator,int paused);
/* Pause (1) or resume (0) one layer's playback and fades. Resuming a
 * layer does not override global pause. */
XGE_API int xge3dAnimatorSetLayerPaused(xge3d_animator *animator,int layer,int paused);
/* Initialize size. Finished means a non-looping clip reached its endpoint;
 * it holds that pose until replaced/stopped. Empty layers are not finished.
 * State reflects successful updates/configuration, pose publishes on Update. */
XGE_API int xge3dAnimatorGetPlayback(const xge3d_animator *animator,int layer,xge3d_playback_info_t *out);
/* 推进全部动画层并发布新的节点姿态、事件和根运动。 */
XGE_API int xge3dAnimatorUpdate(xge3d_animator *animator, float delta_seconds);
/* Up to 1024 events are copied in ascending clip-time order per layer. The
 * input layer field is ignored. First successful Update includes its start
 * time; later updates emit (old,new], including each loop's zero/end marks.
 * Layer 0 is queued before layer 1; zero-weight layers still advance/events.
 * Events survive until polled. More than 4096 pending events makes Update
 * fail before publishing time, pose, motion or events. */
XGE_API int xge3dAnimatorSetEvents(xge3d_animator *animator, int layer, const xge3d_animation_event_t *events, size_t count);
/* 按时间顺序取出一个待处理动画事件。 */
XGE_API int xge3dAnimatorNextEvent(xge3d_animator *animator, xge3d_animation_event_t *out);
/* Selected components are removed from the bone pose. Motion accumulates in
 * that bone's parent coordinates until Take; the application applies movement
 * after its own collision checks. flags=0 disables extraction. */
XGE_API int xge3dAnimatorSetRootMotion(xge3d_animator *animator, size_t target_node, uint32_t flags);
/* 取出并清空动画器累计的根运动。 */
XGE_API int xge3dAnimatorTakeRootMotion(xge3d_animator *animator, xge3d_root_motion_t *out);
/* Bone nodes can parent ordinary scene nodes to implement sockets. */
XGE_API int xge3dAnimatorBoneNode(xge3d_animator *animator, const char *name, xge3d_node_t *out);
#endif
#endif
/* Screen coordinates are framebuffer pixels from the top-left. Ray origin is
 * on the near plane. SceneRaycast normalizes nonzero directions and returns
 * distances in metres; max_distance must be positive. Visible mesh triangles
 * are tested on both sides; no hit returns NOT_FOUND with a cleared output. */
XGE_API int xge3dCameraScreenRay(const xge3d_camera_t *camera, float x, float y,
    float width, float height, xge3d_ray_t *out);
/* 对场景可见网格执行最近三角形射线检测。 */
XGE_API int xge3dSceneRaycast(xge3d_scene *scene, const xge3d_ray_t *ray,
    float max_distance, xge3d_hit_t *out);
/* Borrowed immutable CPU geometry, valid until mesh update or final release. */
XGE_API int xge3dMeshGetData(const xge3d_mesh *mesh, xge3d_mesh_desc_t *out);
/* Copy the vertex at a zero-based index. Out-of-range returns
 * XGE_ERROR_NOT_FOUND and leaves *out unchanged. */
XGE_API int xge3dMeshVertexAt(const xge3d_mesh *mesh,size_t index,xge3d_vertex_t *out);
/* Copy the index at a zero-based offset, widening U16 to U32 if needed.
 * Out-of-range and non-indexed meshes return XGE_ERROR_NOT_FOUND. */
XGE_API int xge3dMeshIndexAt(const xge3d_mesh *mesh,size_t index,uint32_t *out);
/* 返回网格在模型局部空间中的轴对齐边界。 */
XGE_API int xge3dMeshGetBounds(const xge3d_mesh *mesh, xge3d_aabb_t *out);
/* Borrowed immutable mesh, invalidated by node replacement/deletion. */
XGE_API int xge3dNodeGetMesh(xge3d_scene *scene, xge3d_node_t node, const xge3d_mesh **out);
/* Returns NULL with XGE_OK when the node has no mesh. If the mesh came
 * from the raw C API, its outstanding references must remain on this thread. */
XGE_API int xge3dNodeGetMeshOwned(xge3d_scene *scene,xge3d_node_t node,xge3d_mesh **out);
/* Conservative world bounds; descendants are optional, visibility is ignored.
 * Empty geometry returns NOT_FOUND. Skin bounds follow the current pose. */
XGE_API int xge3dNodeGetBounds(xge3d_scene *scene, xge3d_node_t node, int descendants, xge3d_aabb_t *out);
/* Basic queries normalize ray directions; starts inside volumes return 0 m.
 * No hit clears the output and returns NOT_FOUND. */
XGE_API int xge3dRayAabb(const xge3d_ray_t *ray, const xge3d_aabb_t *box, float max_distance, float *out_distance);
/* 检测射线与球体并返回最近命中距离。 */
XGE_API int xge3dRaySphere(const xge3d_ray_t *ray, const xge3d_sphere_t *sphere, float max_distance, float *out_distance);
/* 检测射线与双面三角形并返回命中信息。 */
XGE_API int xge3dRayTriangle(const xge3d_ray_t *ray, const xge3d_vec3_t triangle[3], float max_distance, xge3d_hit_t *out);
/* Predicates return 1 for overlap, 0 for separation or invalid arguments. */
XGE_API int xge3dAabbIntersects(const xge3d_aabb_t *a, const xge3d_aabb_t *b);
/* 判断球体与轴对齐包围盒是否重叠。 */
XGE_API int xge3dSphereIntersectsAabb(const xge3d_sphere_t *sphere, const xge3d_aabb_t *box);
/* 判断包围盒是否与相机视锥相交。 */
XGE_API int xge3dCameraIntersectsAabb(const xge3d_camera_t *camera, const xge3d_aabb_t *box);
/* Returns visible mesh handles; count is the total required capacity. A short
 * output receives its prefix then returns BUFFER_TOO_SMALL. NULL/capacity=0
 * is a count-only call and returns OK. This is conservative broad phase. */
XGE_API int xge3dSceneQueryAabb(xge3d_scene *scene, const xge3d_aabb_t *box,
    xge3d_node_t *nodes, size_t capacity, size_t *out_count);
/* Foundation additions are separate from legacy descriptors to preserve ABI. */
typedef struct xge3d_work_budget_t { size_t nodes; uint64_t microseconds; } xge3d_work_budget_t;
typedef struct xge3d_query_filter_t { uint32_t layers; int include_hidden; } xge3d_query_filter_t;
typedef struct xge3d_scene_stats_t {
    uint32_t size;
    uint64_t world_updates, bounds_updates, spatial_builds, spatial_refits,
        query_tree_visits, query_mesh_tests, destroyed_nodes;
    size_t nodes, spatial_bytes;
} xge3d_scene_stats_t;
typedef struct xge3d_renderer_options_t {
    uint32_t size, render_layers, shadow_layers, max_lights;
    int profiling; /* Optional nonblocking GPU timestamps where supported. */
} xge3d_renderer_options_t;
typedef struct xge3d_render_profile_t {
    uint32_t size;
    uint64_t total_cpu_us, collect_cpu_us, shadow_cpu_us, submit_cpu_us, gpu_ns;
    uint64_t gpu_sample; /* Render-call sequence of the completed GPU sample. */
    uint32_t candidate_lights, selected_lights, skipped_lights;
    int gpu_available; /* 0 means unsupported, disabled, or no completed sample. */
} xge3d_render_profile_t;
typedef struct xge3d_resource_info_t {
    uint32_t size;
    uint64_t cpu_payload_bytes, gpu_payload_bytes;
    size_t vertices, indices, textures;
    uint32_t references;
} xge3d_resource_info_t;
/* Payload estimates, not allocator overhead or actual driver/VRAM residency. */
XGE_API int xge3dMeshResourceInfo(const xge3d_mesh *mesh, xge3d_resource_info_t *out);
/* 返回 3D 纹理的 CPU/GPU 载荷估算和引用数。 */
XGE_API int xge3dTextureResourceInfo(const xge3d_texture *texture, xge3d_resource_info_t *out);
/* 读取场景维护、查询和空间索引统计，可选择读取后清零。 */
XGE_API int xge3dSceneStats(xge3d_scene *scene, xge3d_scene_stats_t *out, int reset);
/* Exact query output order is unspecified. Hidden visual geometry can be queried
 * independently; this does not create physics or gameplay collision objects. */
XGE_API int xge3dSceneQueryAabbEx(xge3d_scene *scene, const xge3d_aabb_t *box,
    const xge3d_query_filter_t *filter, xge3d_node_t *nodes, size_t capacity, size_t *out_count);
/* 按查询过滤器执行场景射线检测。 */
XGE_API int xge3dSceneRaycastEx(xge3d_scene *scene, const xge3d_ray_t *ray,
    float max_distance, const xge3d_query_filter_t *filter, xge3d_hit_t *out);
/* 立即构建或更新场景空间查询索引。 */
XGE_API int xge3dScenePrepareSpatial(xge3d_scene *scene);
/* Layers apply to this node, visibility still inherits through the hierarchy. */
XGE_API int xge3dNodeSetLayers(xge3d_scene *scene, xge3d_node_t node,
    uint32_t render_layers, uint32_t query_layers, uint32_t shadow_layers);
/* Hide and lock a subtree, then remove at most budget.nodes leaf nodes. Zero
 * nodes pauses; time is a soft limit between nodes. Continue with the same root
 * until completed=1. All borrowed subtree handles become unusable immediately.
 * GPU resources must be retired on their context thread. SceneFree drains it. */
XGE_API int xge3dNodeDestroyStep(xge3d_scene *scene, xge3d_node_t root,
    const xge3d_work_budget_t *budget, int *completed);
/* 返回渲染器过滤、灯光和统计的默认选项。 */
XGE_API xge3d_renderer_options_t xge3dRendererOptionsDefault(void);
/* 设置渲染器选项，结构体 size 字段用于版本校验。 */
XGE_API int xge3dRendererSetOptions(xge3d_renderer *renderer, const xge3d_renderer_options_t *options);
/* 读取最近完成的渲染 CPU/GPU 性能统计。 */
XGE_API int xge3dRendererProfile(const xge3d_renderer *renderer, xge3d_render_profile_t *out);
/* Preallocate the shadow atlas explicitly (0 means no atlas). One allocation is
 * one soft-budget operation; a driver allocation cannot be preempted. */
#if XGE3D_ENABLE_ASYNC
XGE_API int xge3dRendererPrepare(xge3d_renderer *renderer, int shadow_resolution,
    const xge3d_upload_budget_t *budget, xge3d_upload_stats_t *out);
#endif
/* 增加网格引用计数。 */
XGE_API int xge3dMeshAddRef(xge3d_mesh *mesh);
/* 增加材质引用计数。 */
XGE_API int xge3dMaterialAddRef(xge3d_material *material);
/* 增加 3D 纹理引用计数。 */
XGE_API int xge3dTextureAddRef(xge3d_texture *texture);
/* Shared quota for live XRT heap requests made by bounded model/clip loads,
 * including parser, decoder scratch, queued results and retained allocations.
 * Charges follow blocks across threads and survive scope/owner destruction.
 * Not RSS/VRAM: excludes pool backing, allocator/OS/driver overhead, instance
 * and animator allocations outside a load, and external allocator callbacks.
 * Realloc reserves old+new until the old block is released. Zero-byte requests
 * cost one byte. Default loaders/legacy synchronous loads remain unlimited. */
typedef struct xallocationbudget xge3d_decode_budget;
typedef struct xge3d_decode_budget_info_t {
    size_t size;
    uint64_t limit,live_bytes,peak_bytes,live_allocations,rejections;
} xge3d_decode_budget_info_t;
/* 创建共享的解码内存配额。 */
XGE_API int xge3dDecodeBudgetCreate(uint64_t bytes,xge3d_decode_budget **out);
/* Acquire an independent native owner. NULL/failure clears out; success
 * transfers one reference. Quotas remain live while charged blocks/scopes do. */
XGE_API int xge3dDecodeBudgetShareOwned(xge3d_decode_budget *budget,xge3d_decode_budget **out);
/* 释放解码配额引用；活跃分配仍按内部引用完成记账。 */
XGE_API void xge3dDecodeBudgetFree(xge3d_decode_budget *budget);
/* 查询解码配额限制、峰值、活跃分配与拒绝次数。 */
XGE_API int xge3dDecodeBudgetInfo(xge3d_decode_budget *budget,xge3d_decode_budget_info_t *out);
/* 更新解码配额上限，不回收已存在的活跃分配。 */
XGE_API int xge3dDecodeBudgetSetLimit(xge3d_decode_budget *budget,uint64_t bytes);
#if XGE3D_ENABLE_MODEL
typedef struct xge3d_instance_builder xge3d_instance_builder;
/* Retained asset storage for admission budgets. Includes encoded source,
 * glTF parser allocations/external buffers, container capacities, meshes,
 * materials and texture pixels. GPU required includes the full mip chain.
 * Excludes temporary decode peaks, scene instances/animators/collision indexes, allocator and
 * driver overhead. Shared resources are conservatively counted per asset.
 * Query immutable loaded assets without concurrent mutation/retirement. */
typedef struct xge3d_asset_memory_t {
    size_t size;
    uint64_t cpu_storage_bytes, gpu_required_bytes, source_bytes, parser_bytes;
} xge3d_asset_memory_t;
/* Managed loads use the resource URI rules of the raw API. A NULL budget
 * selects unlimited decoding. Provider-owned input is detached before parsing.
 * Loaded assets are creator-thread resources. Scene nodes retain their assets
 * independently, including when moved outside the original instance root. */
XGE_API int xge3dModelLoadOwned(const char *uri,xge3d_decode_budget *budget,xge3d_model **out);
/* Decode a copy of 1..INT_MAX bytes into a managed model. base_uri is
 * used for external assets. The decode budget is optional; failure leaves
 * *out NULL. */
XGE_API int xge3dModelLoadMemoryOwned(const void *data,size_t size,const char *base_uri,
    xge3d_decode_budget *budget,xge3d_model **out);
/* Retain the same managed model on its creator thread. Retirement blocks
 * new references; failure leaves *out NULL. */
XGE_API int xge3dModelShareOwned(xge3d_model *model,xge3d_model **out);
/* Release one managed model reference on its creator thread. Discard it
 * iff *consumed, even if final graphics owner cleanup fails. */
XGE_API int xge3dModelReleaseOwnerChecked(xge3d_model *model,bool *consumed);
/* Release one managed model reference without reporting consumption. Use
 * ModelReleaseOwnerChecked when deciding whether to retry. */
XGE_API int xge3dModelReleaseChecked(xge3d_model *model);
/* 在共享解码配额约束下从 URI 加载模型。 */
XGE_API int xge3dModelLoadBudget(const char *uri,xge3d_decode_budget *budget,xge3d_model **out);
/* 在共享解码配额约束下从内存加载模型。 */
XGE_API int xge3dModelLoadMemoryBudget(const void *data,size_t size,const char *base_uri,
    xge3d_decode_budget *budget,xge3d_model **out);
#if XGE3D_ENABLE_ANIMATION
/* 在共享解码配额约束下加载动画剪辑。 */
XGE_API int xge3dClipLoadBudget(const char *uri,size_t animation,xge3d_decode_budget *budget,xge3d_clip **out);
/* Optional quota covers source decode and clip track storage. */
XGE_API int xge3dClipLoadOwned(const char *uri,size_t animation,xge3d_decode_budget *budget,xge3d_clip **out);
#endif
/* 查询模型保留的 CPU 存储和预估 GPU 载荷。 */
XGE_API int xge3dModelMemoryInfo(const xge3d_model *model, xge3d_asset_memory_t *out);
#if XGE3D_ENABLE_ASYNC
/* Owner thread, only while loader has no requests. Retains budget; NULL
 * removes it. The shared quota must cover retained models and decode scratch.
 * An exhausted quota fails the request without allocating the denied block. */
XGE_API int xge3dLoaderSetDecodeBudget(xge3d_loader *loader,xge3d_decode_budget *budget);
/* Available from CPU_READY through READY, before Take. Cached CPU admission
 * footprint; does not expose a model pointer or start GPU work. */
XGE_API int xge3dLoaderMemoryInfo(xge3d_loader *loader, xge3d_request_t request,
    xge3d_asset_memory_t *out);
#endif
#if XGE3D_ENABLE_ANIMATION
/* Includes retained source model and decoded track capacities. Two clips
 * sharing one source model each include it: conservative, never deduplicated. */
XGE_API int xge3dClipMemoryInfo(const xge3d_clip *clip, xge3d_asset_memory_t *out);
#endif
/* 增加模型引用计数。 */
XGE_API int xge3dModelAddRef(xge3d_model *model);
/* 返回模型聚合资源载荷估算和引用信息。 */
XGE_API int xge3dModelResourceInfo(const xge3d_model *model, xge3d_resource_info_t *out);
/* Staging remains hidden. Take publishes the whole instance; failures never
 * publish a partial instance. Keep the raw scene live until Free. */
XGE_API int xge3dModelInstanceBegin(xge3d_scene *scene, xge3d_model *model,
    xge3d_node_t parent, xge3d_instance_builder **out);
/* Retains independent owners of the managed scene and model and requires
 * creator-thread Step, Take and release. Free cancels synchronously. */
XGE_API int xge3dModelInstanceBeginOwned(xge3d_scene *scene, xge3d_model *model,
    xge3d_node_t parent, xge3d_instance_builder **out);
/* Close the managed builder on its creator thread, destroying any untaken
 * instance. Retry cleanup only if *consumed is false. */
XGE_API int xge3dModelInstanceReleaseOwnerChecked(xge3d_instance_builder *builder,bool *consumed);
/* Release a managed builder without reporting consumption. A root already
 * published by ModelInstanceTake remains in the scene. */
XGE_API int xge3dModelInstanceReleaseChecked(xge3d_instance_builder *builder);
/* 按节点数和软时间预算推进模型实例构建。 */
XGE_API int xge3dModelInstanceStep(xge3d_instance_builder *builder,
    const xge3d_work_budget_t *budget, int *completed);
/* 原子发布已完成的模型实例并返回根节点。 */
XGE_API int xge3dModelInstanceTake(xge3d_instance_builder *builder, xge3d_node_t *out);
/* 取消并释放未发布的模型实例构建器。 */
XGE_API void xge3dModelInstanceFree(xge3d_instance_builder *builder);
#endif
#if XGE3D_ENABLE_ANIMATION
#define XGE3D_ANIMATION_MAX_LAYERS 8
#define XGE3D_ANIMATION_OVERRIDE 0
#define XGE3D_ANIMATION_ADDITIVE 1
typedef struct xge3d_skin_binding_t {
    const xge3d_node_t *joints;
    const xge3d_mat4_t *inverse_bind; /* NULL selects identity. */
    size_t count;
} xge3d_skin_binding_t;
/* Explicit joint order follows the mesh's vertex indices. Copies bindings,
 * validates all joints/weights; failure preserves the old skin. NULL unbinds.
 * Multiple meshes may use the SAME joint nodes without extra animators. */
XGE_API int xge3dNodeBindSkin(xge3d_scene *scene, xge3d_node_t node, const xge3d_skin_binding_t *binding);
/* Copy a nonempty joint array in mesh index order. Supply one inverse bind
 * matrix per joint or NULL and zero for identity matrices. Use NodeBindSkin
 * with NULL to unbind. */
XGE_API int xge3dNodeBindSkinArrays(xge3d_scene *scene,xge3d_node_t node,
    const xge3d_node_t *joints,size_t count,const xge3d_mat4_t *inverse_bind,size_t inverse_count);
/* Owned snapshot of consecutive native matrices, allocated by xrtMalloc. */
XGE_API int xge3dNodeSkinPaletteBytes(xge3d_scene *scene,xge3d_node_t node,uint8_t **out,uint64_t *size);
/* Copy one current mesh-local skin matrix by zero-based joint index.
 * An unskinned node or out-of-range joint returns XGE_ERROR_NOT_FOUND. */
XGE_API int xge3dNodeSkinMatrixAt(xge3d_scene *scene,xge3d_node_t node,size_t joint,xge3d_mat4_t *out);
/* Copies the current mesh-local matrices once. Requires an owned scene.
 * The result has no scene/GPU references and stays valid across pose changes,
 * node deletion and engine shutdown. Use and retire it on its creator thread. */
typedef struct xge3d_skin_palette xge3d_skin_palette;
/* Pin an owned scene for the copy and return one independent reference to
 * the current palette. An unskinned node returns XGE_ERROR_NOT_FOUND. */
XGE_API int xge3dNodeAcquireSkinPalette(xge3d_scene *scene,xge3d_node_t node,xge3d_skin_palette **out);
/* Retain the same immutable palette on its creator thread. A wrong thread
 * or reference count overflow returns XGE_ERROR_INVALID_STATE. */
XGE_API int xge3dSkinPaletteAddRef(xge3d_skin_palette *palette);
/* Release one palette reference on its creator thread. The last release
 * invalidates all borrowed matrix pointers. */
XGE_API int xge3dSkinPaletteReleaseChecked(xge3d_skin_palette *palette);
/* Borrowed immutable array. Keep a palette reference while accessing it. */
XGE_API int xge3dSkinPaletteMatrices(const xge3d_skin_palette *palette,const xge3d_mat4_t **data,size_t *count);
#if XGE3D_ENABLE_ASYNC
/* 按上传预算预热节点蒙皮所需的 GPU 数据。 */
XGE_API int xge3dNodePrepareSkin(xge3d_scene *scene, xge3d_node_t node,
    const xge3d_upload_budget_t *budget, xge3d_upload_stats_t *out);
#endif
/* 设置动画层使用覆盖或加法混合模式。 */
XGE_API int xge3dAnimatorSetLayerMode(xge3d_animator *animator, int layer, int mode);
/* Source-model node indices. Postprocess after Update, before rendering; the
 * next Update resamples the clip. No gameplay or IK policy is implicit. */
XGE_API int xge3dAnimatorGetPose(xge3d_animator *animator, size_t node, xge3d_transform_t *out);
/* 在当前更新周期覆盖指定源节点的动画姿态。 */
XGE_API int xge3dAnimatorSetPose(xge3d_animator *animator, size_t node, const xge3d_transform_t *pose);
#endif
#if XGE3D_ENABLE_CACHE
typedef struct xge3d_cache xge3d_cache;
#define XGE3D_CACHE_RESOURCE_PROVIDERS 1u
typedef struct xge3d_cache_desc_t {
    uint32_t size, flags; size_t max_models, max_requests;
    uint64_t cpu_bytes, gpu_bytes; /* Soft resident cache targets; 0 unlimited. */
    xge3d_decode_budget *decode_budget; /* Optional hard load quota, retained. */
} xge3d_cache_desc_t;
typedef struct xge3d_cache_stats_t {
    /* Unique retained asset storage. Excludes cache bookkeeping, pending decode
     * jobs, scene instances/collision indexes, allocator and driver overhead. */
    uint32_t size; size_t models, textures, requests, pending;
    uint64_t cpu_storage_bytes,gpu_required_bytes,hits,misses,coalesced,evictions,shared_textures;
    int over_budget; /* Live client references/requests are never forcibly evicted. */
} xge3d_cache_stats_t;
/* Return a soft target of 64 models and a limit of 256 request handles,
 * with no byte limits, decode budget or provider flag. */
XGE_API xge3d_cache_desc_t xge3dCacheDefault(void);
/* Explicit owner-thread object; no hidden global cache and no cross-context
 * GPU reuse. Local file keys are absolute lexical paths (not symlink identity).
 * Provider URIs are exact strings. The provider registry must remain stable
 * until CacheFree completes. The worker is created lazily on first Request. */
XGE_API int xge3dCacheCreate(const xge3d_cache_desc_t *desc,xge3d_cache **out);
/* Managed cache and models keep independent graphics owners. Shared assets
 * published by this cache reject in-place mutation. */
XGE_API int xge3dCacheCreateOwned(const xge3d_cache_desc_t *desc,xge3d_cache **out);
/* Close on the owner thread, joining the loader if present and releasing
 * all requests and cache references. Client model references remain valid. */
XGE_API int xge3dCacheFree(xge3d_cache *cache);
/* Close a managed cache and report whether it was consumed. Retry close
 * only if *consumed is false; the loader may already have shut down. */
XGE_API int xge3dCacheReleaseOwnerChecked(xge3d_cache *cache,bool *consumed);
/* Returns an owned model reference. Shared models/materials/textures are treated
 * as immutable; instance node colors/material overrides remain independent. */
XGE_API int xge3dCacheLoad(xge3d_cache *cache,const char *uri,xge3d_model **out);
/* Remove unused entries to meet soft targets. Clear removes all UNUSED entries.
 * Budgets exclude decode peaks, instances, allocator and driver overhead. */
XGE_API int xge3dCacheTrim(xge3d_cache *cache);
/* Evict unused entries even below the soft targets. Outstanding request
 * handles and external model references prevent eviction. */
XGE_API int xge3dCacheClear(xge3d_cache *cache);
/* Set out->size to sizeof(*out). Read storage and counters without resetting
 * them. The requests field counts handles; pending counts loader jobs. */
XGE_API int xge3dCacheStats(xge3d_cache *cache,xge3d_cache_stats_t *out);
#if XGE3D_ENABLE_ASYNC
typedef struct xge3d_cache_request_t {uint64_t slot,cache;} xge3d_cache_request_t;
/* Same-key requests share ONE loader job. Each request has independent
 * cancellation/lifetime. Last-subscriber cancellation cancels underlying work.
 * Failed keys may be requested again; earlier failed requests remain terminal. */
XGE_API int xge3dCacheRequest(xge3d_cache *cache,const char *uri,xge3d_cache_request_t *out);
/* Poll one request without consuming it. XGE_OK means the query succeeded;
 * inspect state, result and pending_cleanup for the job outcome. */
XGE_API int xge3dCacheStatus(xge3d_cache *cache,xge3d_cache_request_t request,xge3d_request_info_t *out);
/* Cancel this subscription only. The last active subscriber cancels the
 * job. The handle remains queryable and still needs CacheRelease. */
XGE_API int xge3dCacheCancel(xge3d_cache *cache,xge3d_cache_request_t request);
/* Invalidate the request handle, cancelling its subscription if still
 * active. Other subscribers retain their own handles. */
XGE_API int xge3dCacheRelease(xge3d_cache *cache,xge3d_cache_request_t request);
/* Retain the ready model for the caller and release this request on
 * success. Cancelled or unready requests return XGE_ERROR_INVALID_STATE. */
XGE_API int xge3dCacheTake(xge3d_cache *cache,xge3d_cache_request_t request,xge3d_model **out);
/* Advance loader work under the required upload budget, publish ready
 * models and trim the cache. Stats are optional; check each request for
 * individual failures. */
XGE_API int xge3dCachePump(xge3d_cache *cache,const xge3d_upload_budget_t *budget,xge3d_upload_stats_t *out);
#endif
#endif
#if XGE3D_ENABLE_COLLISION
#define XGE3D_SHAPE_SPHERE 0
#define XGE3D_SHAPE_BOX 1
#define XGE3D_SHAPE_CAPSULE 2
#define XGE3D_SHAPE_MESH 3
typedef struct xge3d_shape_t {
    int type;
    xge3d_vec3_t center, half_extents;
    float radius, half_height; /* Capsule's segment follows local Y; excludes caps. */
    xge3d_mesh *mesh; /* Static, undeformed triangles. Retained by a collider. */
} xge3d_shape_t;
typedef struct xge3d_collision_filter_t {
    uint32_t layers;
    xge3d_node_t exclude; /* Zero selects none; excludes the entire subtree. */
} xge3d_collision_filter_t;
typedef struct xge3d_collision_hit_t {
    xge3d_node_t node;
    xge3d_vec3_t position, normal;
    float fraction, distance; /* Sweep fraction [0,1], movement length in metres. */
    size_t triangle; /* SIZE_MAX for primitive colliders. */
    int started_overlapping;
} xge3d_collision_hit_t;
typedef struct xge3d_collision_stats_t { size_t colliders, triangle_bvh_bytes;uint64_t triangle_tests; } xge3d_collision_stats_t;
/* Pointer-free shape settings. Mesh colliders pass their mesh separately. */
typedef struct xge3d_shape_settings_t {
    int type;xge3d_vec3_t center,half_extents;float radius,half_height;
} xge3d_shape_settings_t;
/* Return settings centered at the origin with radius, half-height and
 * all half-extents set to .5. Pass a mesh separately for mesh colliders. */
XGE_API xge3d_shape_settings_t xge3dShapeSettingsDefault(int type);
/* Select all query layers and exclude no subtree. Render visibility does
 * not filter explicit colliders. */
XGE_API xge3d_collision_filter_t xge3dCollisionFilterDefault(void);
/* Copy the required settings. XGE3D_SHAPE_MESH requires and retains a mesh;
 * other types require NULL. To clear, pass NULL as the shape to NodeSetCollider. */
XGE_API int xge3dNodeSetColliderSettings(xge3d_scene *scene,xge3d_node_t node,
    const xge3d_shape_settings_t *shape,xge3d_mesh *mesh);
/* Copy the collider parameters without its mesh. No collider returns
 * XGE_ERROR_NOT_FOUND and zeroes *out. */
XGE_API int xge3dNodeColliderSettings(xge3d_scene *scene,xge3d_node_t node,xge3d_shape_settings_t *out);
/* Retain the collider mesh independently of the node. A valid node with
 * no collider or a primitive collider returns XGE_OK with *out NULL. */
XGE_API int xge3dNodeColliderMeshOwned(xge3d_scene *scene,xge3d_node_t node,xge3d_mesh **out);
/* Reusable bounded result storage. With zero capacity, queries only count. */
typedef struct xge3d_query_results xge3d_query_results;
typedef struct xge3d_query_results_info_t {size_t capacity,written,required;} xge3d_query_results_info_t;
/* Create reusable node-handle storage for AABB and overlap queries.
 * Use and release it on the creating thread; zero capacity only counts. */
XGE_API int xge3dNodeResultsCreate(size_t capacity,xge3d_query_results **out);
/* Resize node or contact storage on its creator thread. Success resets
 * both written and required, even if capacity is unchanged. */
XGE_API int xge3dQueryResultsResize(xge3d_query_results *results,size_t capacity);
/* Read capacity, the stored prefix length (written) and the full match
 * count (required), including after XGE_ERROR_BUFFER_TOO_SMALL. */
XGE_API int xge3dQueryResultsInfo(const xge3d_query_results *results,xge3d_query_results_info_t *out);
/* Copy the node handle at a zero-based index. Contact results are invalid
 * here; an index at or beyond written returns XGE_ERROR_NOT_FOUND. */
XGE_API int xge3dQueryResultsNodeAt(const xge3d_query_results *results,size_t index,xge3d_node_t *out);
/* Free node or contact results on their creator thread. Wrong-thread
 * release returns XGE_ERROR_INVALID_STATE with *consumed false. */
XGE_API int xge3dQueryResultsRelease(xge3d_query_results *results,bool *consumed);
/* Free either result type on its creator thread without a consumed flag.
 * On failure the caller still owns the storage. */
XGE_API int xge3dQueryResultsReleaseChecked(xge3d_query_results *results);
/* Select all query layers but skip nodes hidden directly or by an ancestor. */
XGE_API xge3d_query_filter_t xge3dQueryFilterDefault(void);
/* Collect nodes whose spatial bounds intersect box. Zero capacity counts;
 * short nonzero storage keeps a prefix and returns XGE_ERROR_BUFFER_TOO_SMALL. */
XGE_API int xge3dSceneQueryAabbInto(xge3d_scene *scene,const xge3d_aabb_t *box,
    const xge3d_query_filter_t *filter,xge3d_query_results *results);
/* Collect colliders overlapping a sphere, box or capsule under a nonsingular
 * affine transform. Use node results; a short buffer retains the prefix
 * and the full required count. */
XGE_API int xge3dSceneOverlapInto(xge3d_scene *scene,const xge3d_shape_settings_t *shape,
    const xge3d_mat4_t *world,const xge3d_collision_filter_t *filter,xge3d_query_results *results);
/* Translate a sphere, box or capsule by motion and return the earliest
 * collider hit. Initial overlap has fraction zero; a miss returns
 * XGE_ERROR_NOT_FOUND. */
XGE_API int xge3dSceneSweepSettings(xge3d_scene *scene,const xge3d_shape_settings_t *shape,const xge3d_mat4_t *world,
    xge3d_vec3_t motion,const xge3d_collision_filter_t *filter,xge3d_collision_hit_t *out);
/* Default sphere radius .5. Explicit colliders ignore render visibility and use
 * NodeSetLayers' query layers. Affine transforms apply to the complete shape. */
XGE_API xge3d_shape_t xge3dShapeDefault(int type);
/* Copy the shape and retain its mesh, or pass NULL to remove the collider.
 * A failed replacement leaves the existing collider intact. */
XGE_API int xge3dNodeSetCollider(xge3d_scene *scene,xge3d_node_t node,const xge3d_shape_t *shape);
/* Borrowed mesh in the returned shape; NULL binding is reported NOT_FOUND. */
XGE_API int xge3dNodeGetCollider(xge3d_scene *scene,xge3d_node_t node,xge3d_shape_t *out);
/* Convex query shape: sphere/box/capsule. World transform must be nonsingular
 * affine. Short output returns a prefix and BUFFER_TOO_SMALL; NULL/0 counts. */
XGE_API int xge3dSceneOverlapShape(xge3d_scene *scene,const xge3d_shape_t *shape,const xge3d_mat4_t *world,
    const xge3d_collision_filter_t *filter,xge3d_node_t *nodes,size_t capacity,size_t *count);
/* Linear translation only; initial overlap returns fraction 0. Contact positions
 * are surface witnesses; initial-overlap normals are a fallback, not an EPA
 * penetration solution. Near-touch tolerance is 1e-5 m. No rigid-body solver. */
XGE_API int xge3dSceneSweepShape(xge3d_scene *scene,const xge3d_shape_t *shape,const xge3d_mat4_t *world,
    xge3d_vec3_t motion,const xge3d_collision_filter_t *filter,xge3d_collision_hit_t *out);
/* Cast against explicit colliders, normalizing the direction. max_distance
 * must be positive and finite. Return XGE_ERROR_NOT_FOUND on a miss. */
XGE_API int xge3dSceneCollisionRaycast(xge3d_scene *scene,const xge3d_ray_t *ray,float max_distance,
    const xge3d_collision_filter_t *filter,xge3d_collision_hit_t *out);
/* Count all live colliders, but count triangle BVH storage only once per
 * mesh. Reading the cumulative triangle test count does not reset it. */
XGE_API int xge3dSceneCollisionStats(xge3d_scene *scene,xge3d_collision_stats_t *out);
#endif
#if XGE3D_ENABLE_SCENE
#define XGE3D_CLONE_USER_DATA 1u
/* Matrix getters preserve exact affine transforms. TRS getter rejects singular
 * or sheared matrices with UNSUPPORTED and leaves output unchanged. */
XGE_API int xge3dNodeGetTransform(xge3d_scene *scene,xge3d_node_t node,xge3d_transform_t *out);
/* Write the parent handle. A scene root returns XGE_OK with a zero handle;
 * an invalid node returns XGE_ERROR_INVALID_ARGUMENT. */
XGE_API int xge3dNodeGetParent(xge3d_scene *scene,xge3d_node_t node,xge3d_node_t *out);
/* Zero parent enumerates scene roots. Order is unspecified; stale handles fail. */
XGE_API size_t xge3dNodeChildCount(xge3d_scene *scene,xge3d_node_t parent);
/* Return a child by zero-based index, or a scene root for a zero parent.
 * An invalid parent or out-of-range index returns a zero handle. */
XGE_API xge3d_node_t xge3dNodeChildAt(xge3d_scene *scene,xge3d_node_t parent,size_t index);
/* Copy the name (at most 1 MiB including the terminator). NULL or an
 * empty string clears it. Failure preserves the previous name. */
XGE_API int xge3dNodeSetName(xge3d_scene *scene,xge3d_node_t node,const char *name);
/* Borrowed until rename/delete. NULL means unnamed or invalid. UTF-8 byte match. */
XGE_API const char *xge3dNodeName(xge3d_scene *scene,xge3d_node_t node);
/* Find the first exact byte match in the subtree including root, or the
 * whole scene for a zero root. A miss returns XGE_ERROR_NOT_FOUND and
 * a zero handle. */
XGE_API int xge3dNodeFind(xge3d_scene *scene,xge3d_node_t root,const char *name,xge3d_node_t *out);
/* Borrowed application pointer, never freed by XGE. Clone clears it by default. */
XGE_API int xge3dNodeSetUserData(xge3d_scene *scene,xge3d_node_t node,void *data);
/* Borrow the application pointer without retaining it. NULL means an
 * invalid node or no pointer set. */
XGE_API void *xge3dNodeUserData(xge3d_scene *scene,xge3d_node_t node);
/* Store an independent snapshot of plain XRT data and release it with the
 * node. NULL clears the attachment. Pointer values, handles, nominal objects
 * and cycles are rejected. The borrowed UserData slot is separate. */
XGE_API int xge3dNodeSetUserValue(xge3d_scene *scene,xge3d_node_t node,const xvalue *value);
/* Retain an already independent plain-data snapshot. The caller must supply
 * the same data accepted by SetUserValue and treat its entire graph as
 * immutable once published. The scene retains its own reference, so the
 * caller can release theirs on either success or failure. NULL clears the
 * attachment. Failure leaves the previous attachment unchanged. */
XGE_API int xge3dNodeSetUserValueSnapshot(xge3d_scene *scene,xge3d_node_t node,const xvalue *snapshot);
/* Returns an owned independent snapshot, or NULL for an empty attachment.
 * XGE3D_CLONE_USER_DATA preserves both attachment slots when cloning. */
XGE_API int xge3dNodeCopyUserValue(xge3d_scene *scene,xge3d_node_t node,xvalue **out);
/* Copies hierarchy, names, matrices, layers, LOD, colliders and model/skin
 * bindings; shares immutable assets. Skin joints must be inside the subtree.
 * New skins/animators are independent; create an Animator for the cloned model.
 * Failure rolls back all new nodes. Local matrices are preserved on reparent. */
XGE_API int xge3dNodeClone(xge3d_scene *scene,xge3d_node_t source,xge3d_node_t parent,uint32_t flags,xge3d_node_t *out);
#define XGE3D_SCENE_NODE_HIDDEN 1u
typedef struct xge3d_scene_node_desc_t {
    const char *name; size_t parent; /* SIZE_MAX means the returned scene root. */
    xge3d_transform_t transform;
    xge3d_mesh *mesh; xge3d_material *material; uint32_t flags;
#if XGE3D_ENABLE_MODEL
    const char *model_uri;
#endif
} xge3d_scene_node_desc_t;
typedef struct xge3d_scene_desc_t {
    const xge3d_scene_node_desc_t *nodes; size_t count;
#if XGE3D_ENABLE_MODEL
    /* Returns an owned model reference; caller is invoked before staging nodes. */
    int (*load_model)(const char *uri,xge3d_model **out,void *user); void *user;
#endif
} xge3d_scene_desc_t;
/* Pointer-free defaults for hosts that provide name and assets separately. */
typedef struct xge3d_scene_node_defaults_t {
    size_t parent;
    xge3d_transform_t transform;
    uint32_t flags;
} xge3d_scene_node_defaults_t;
/* Return an unnamed node descriptor with no assets, identity transform,
 * zero flags and the loaded hierarchy's root as parent. */
XGE_API xge3d_scene_node_desc_t xge3dSceneNodeDefault(void);
/* Return the pointer-free defaults: SIZE_MAX parent, identity transform
 * and zero flags. */
XGE_API xge3d_scene_node_defaults_t xge3dSceneNodeDefaultsGet(void);
/* Return the SIZE_MAX parent index that attaches a descriptor directly
 * to the root created by scene loading. */
XGE_API size_t xge3dSceneRootParent(void);
/* Write the identity transform (unit scale). NULL is a no-op. */
XGE_API void xge3dSceneNodeTransformDefault(xge3d_transform_t *out);
/* Declarative C data, not a new file format. Parent indices must precede child;
 * supports existing glTF through a resolver (e.g. CacheLoad). Host parses its
 * chosen file format. Failure removes the staged hierarchy and releases assets. */
XGE_API int xge3dSceneLoad(xge3d_scene *scene,xge3d_node_t parent,const xge3d_scene_desc_t *desc,xge3d_node_t *out_root);
#if XGE3D_ENABLE_MODEL
struct xge3d_cache;
/* Resolve model URIs through the optional cache or the managed loader. A
 * parallel model array may be omitted, or must have one entry per node.
 * A row chooses either a URI or an already owned model. Inputs are borrowed
 * for the synchronous call; the resulting hierarchy owns all its assets. */
XGE_API int xge3dSceneLoadOwned(xge3d_scene *scene,xge3d_node_t parent,
    const xge3d_scene_node_desc_t *nodes,size_t count,xge3d_model *const *models,
    size_t model_count,struct xge3d_cache *cache,xge3d_node_t *out_root);
/* Synchronous model resolver. The URI and output are valid during this call.
 * Set retains one model reference; it may be called once. Returning XGE_OK
 * requires a model. A failed callback or Set discards its retained output. */
typedef struct xge3d_scene_model_output_t xge3d_scene_model_output_t;
typedef int (*xge3d_scene_model_resolver_proc)(const xstrview *uri,xge3d_scene_model_output_t *output,void *user);
/* Retain a managed model for this resolver call without consuming the
 * caller's reference. A second call after success marks the output
 * XGE_ERROR_INVALID_STATE. */
XGE_API int xge3dSceneModelOutputSet(xge3d_scene_model_output_t *output,xge3d_model *model);
/* Same staging and model ownership as SceneLoadOwned, with caller resolution
 * for URI rows. A nested managed load on this scene returns XGE_ERROR_BUSY. */
XGE_API int xge3dSceneLoadWithResolver(xge3d_scene *scene,xge3d_node_t parent,
    xge3d_scene_model_resolver_proc resolve,void *user,const xge3d_scene_node_desc_t *nodes,size_t count,
    xge3d_model *const *models,size_t model_count,xge3d_node_t *out_root);
#endif
#endif
#if XGE3D_ENABLE_DYNAMIC
/* Shared materials affect every user. Validation/ref acquisition is transactional;
 * old descriptors and parameters remain intact on failure. Owner thread. */
XGE_API int xge3dMaterialSetDesc(xge3d_material *material,const xge3d_material_desc_t *desc);
/* Straight RGBA8 rows, top-to-bottom like TextureCreate. Uploaded objects require
 * their context thread. Target views are read-only. No new persistent allocation. */
XGE_API int xge3dTextureUpdate(xge3d_texture *texture,int x,int y,int width,int height,
    const void *pixels,int stride);
/* Retains target, follows resize, and decodes its display-premultiplied colors
 * when sampled. Color/emissive slots only. Rendering into the sampled target is
 * rejected. Release view and target before destroying their GL context. */
XGE_API int xge3dTextureFromTarget(xge3d_target *target,xge3d_texture **out);
#endif

#if XGE3D_ENABLE_DEBUG_DRAW
/* Renderer-owned persistent queue. Clear explicitly each frame if rebuilding.
 * Colors are straight linear RGBA, geometry is relative to the scene origin.
 * Lazy GPU allocation; drawn before postprocessing, no depth writes. */
XGE_API void xge3dDebugClear(xge3d_renderer *renderer);
/* Queue a persistent line with straight linear RGB in [0,64] and alpha
 * in [0,1]. depth_test must be 0 or 1. Clear with DebugClear. */
XGE_API int xge3dDebugLine(xge3d_renderer *renderer,xge3d_vec3_t a,xge3d_vec3_t b,const float color[4],int depth_test);
/* Queue the 12 edges of box after applying world to its corners. Failure
 * leaves the previous debug queue intact. */
XGE_API int xge3dDebugBox(xge3d_renderer *renderer,const xge3d_aabb_t *box,const xge3d_mat4_t *world,const float color[4],int depth_test);
/* Queue red X, green Y and blue Z axes from the transformed origin.
 * The nonnegative length is measured before applying world. */
XGE_API int xge3dDebugAxes(xge3d_renderer *renderer,const xge3d_mat4_t *world,float length,int depth_test);
#if XGE3D_ENABLE_COLLISION
/* Queue a transformed wireframe of the shape, using triangle edges for
 * meshes. Failure rolls back lines added by this call. */
XGE_API int xge3dDebugShape(xge3d_renderer *renderer,const xge3d_shape_t *shape,const xge3d_mat4_t *world,const float color[4],int depth_test);
/* Queue a wireframe from value settings. Supply a mesh exactly for
 * XGE3D_SHAPE_MESH; only the generated lines are retained. */
XGE_API int xge3dDebugShapeSettings(xge3d_renderer *renderer,const xge3d_shape_settings_t *shape,xge3d_mesh *mesh,
    const xge3d_mat4_t *world,const float color[4],int depth_test);
#endif
#if XGE3D_ENABLE_ANIMATION
/* Queue a line to the nearest ancestor in the same skin for each joint
 * that has one. Rebuild the lines to reflect pose changes. */
XGE_API int xge3dDebugSkeleton(xge3d_renderer *renderer,xge3d_scene *scene,xge3d_node_t skinned_node,const float color[4],int depth_test);
#endif
#endif

#if XGE3D_ENABLE_MOTION
typedef struct xge3d_contact_t { xge3d_collision_hit_t hit;float depth; } xge3d_contact_t;
typedef struct xge3d_motion_settings_t {
    uint32_t size;int iterations;float margin,max_recovery;
} xge3d_motion_settings_t;
#define XGE3D_MOTION_BLOCKED 1u
#define XGE3D_MOTION_RECOVERED 2u
#define XGE3D_MOTION_LIMITED 4u
typedef struct xge3d_motion_result_t {
    uint32_t size,flags;int iterations,contact_count;
    xge3d_vec3_t displacement,recovery,remainder,normals[8];
} xge3d_motion_result_t;
/* Deepest contact per collider. Normals point toward the query shape; depth is
 * metres along that normal. Touching has depth 0. Same capacity rules as overlap.
 * Zero-volume query shapes may report UNSUPPORTED for penetration resolution. */
XGE_API int xge3dSceneContactShape(xge3d_scene *scene,const xge3d_shape_t *shape,const xge3d_mat4_t *world,
    const xge3d_collision_filter_t *filter,xge3d_contact_t *contacts,size_t capacity,size_t *count);
/* Return size-initialized settings with 8 iterations per phase, a .001 m
 * margin and at most 1 m of overlap recovery. */
XGE_API xge3d_motion_settings_t xge3dMotionDefault(void);
/* Write MotionDefault settings, including the size field. NULL is a no-op. */
XGE_API void xge3dMotionDefaultInto(xge3d_motion_settings_t *out);
/* Pure query: never moves a node. Recovers overlaps then sweeps/slides a convex
 * shape, with finite iteration/distance limits. LIMITED exposes unresolved work.
 * No gravity, stairs, slope policy or rigid-body simulation. */
XGE_API int xge3dSceneMoveShape(xge3d_scene *scene,const xge3d_shape_t *shape,const xge3d_mat4_t *world,
    xge3d_vec3_t movement,const xge3d_collision_filter_t *filter,const xge3d_motion_settings_t *settings,
    xge3d_motion_result_t *out);
/* Create creator-thread storage for SceneContactInto, distinct from node
 * results. Zero capacity counts contacts without storing them. */
XGE_API int xge3dContactResultsCreate(size_t capacity,xge3d_query_results **out);
/* Copy a contact by zero-based index. Node results are invalid here; an
 * index at or beyond written returns XGE_ERROR_NOT_FOUND. */
XGE_API int xge3dQueryResultsContactAt(const xge3d_query_results *results,size_t index,xge3d_contact_t *out);
/* Store the deepest contact per overlapping collider in contact results.
 * Zero capacity counts; short nonzero storage returns XGE_ERROR_BUFFER_TOO_SMALL
 * with a readable prefix. */
XGE_API int xge3dSceneContactInto(xge3d_scene *scene,const xge3d_shape_settings_t *shape,
    const xge3d_mat4_t *world,const xge3d_collision_filter_t *filter,xge3d_query_results *results);
/* Compute convex motion without moving a node. Set out->size to sizeof(*out);
 * NULL settings use MotionDefault. Displacement includes overlap recovery;
 * check XGE3D_MOTION_LIMITED for unresolved work. */
XGE_API int xge3dSceneMoveSettings(xge3d_scene *scene,const xge3d_shape_settings_t *shape,const xge3d_mat4_t *world,
    xge3d_vec3_t movement,const xge3d_collision_filter_t *filter,const xge3d_motion_settings_t *settings,
    xge3d_motion_result_t *out);
#endif

typedef struct xge3d_shader xge3d_shader;
typedef struct xge3d_shader_desc_t {
    uint32_t size;
    const char *vertex,*surface; /* NULL = identity. Function contracts in guide. */
    float bounds_margin; /* Nonnegative local displacement bound, incl shadows. */
} xge3d_shader_desc_t;
#if XGE3D_ENABLE_SHADER
/* Compile on context thread. The same hooks feed normal/skinned/instanced and
 * shadow programs. Four vec4 xge3dParams uniforms are copied per material. */
XGE_API int xge3dShaderCreate(const xge3d_shader_desc_t *desc,xge3d_shader **out);
/* Drop one shader reference; material references keep the shader alive.
 * This form does not report release failures. */
XGE_API void xge3dShaderFree(xge3d_shader *shader);
#endif
/* Compile a managed shader on the graphics creator thread with an active
 * context. Failure clears *out; disabled shaders return XGE_ERROR_UNSUPPORTED. */
XGE_API int xge3dShaderCreateOwned(const xge3d_shader_desc_t *desc,xge3d_shader **out);
/* Retain the same compiled shader, promoting a legacy shader on success.
 * Failure clears *out; disabled shaders return XGE_ERROR_UNSUPPORTED. */
XGE_API int xge3dShaderShareOwned(xge3d_shader *shader,xge3d_shader **out);
/* Release one managed shader reference on its creator thread. Discard it iff
 * *consumed is true. When disabled, returns XGE_ERROR_UNSUPPORTED with no
 * consumption (the consumed output is still required). */
XGE_API int xge3dShaderReleaseOwnerChecked(xge3d_shader *shader,bool *consumed);
/* Same status as ShaderReleaseOwnerChecked, including when disabled, but
 * without reporting whether the reference was consumed. */
XGE_API int xge3dShaderReleaseChecked(xge3d_shader *shader);
/* Retain a new custom shader and copy 16 finite floats; NULL parameters
 * uses zeros and NULL shader removes the custom shader. Returns
 * XGE_ERROR_UNSUPPORTED when custom shaders are disabled. */
XGE_API int xge3dMaterialSetShader(xge3d_material *material,xge3d_shader *shader,const float parameters[16]);

#if XGE3D_ENABLE_BILLBOARD
#define XGE3D_BILLBOARD_ALPHA 0
#define XGE3D_BILLBOARD_ADD 1
typedef struct xge3d_billboard_t {
    xge3d_vec3_t position;
    float width,height,rotation,color[4],uv[4]; /* uv: u,v,width,height; radians. */
    xge3d_texture *texture; /* Retained by renderer queue. NULL = white. */
    int blend,depth_test;
} xge3d_billboard_t;
/* Persistent queue, sorted back-to-front with automatic adjacent batching.
 * Camera-facing quads, straight linear color; no depth writes or shadow casting. */
XGE_API xge3d_billboard_t xge3dBillboardDefault(void);
/* Replace the persistent queue, copying up to 65,536 items and retaining
 * their textures. Zero count clears the queue; failure preserves it. */
XGE_API int xge3dBillboardsSet(xge3d_renderer *renderer,const xge3d_billboard_t *items,size_t count);

typedef struct xge3d_billboard_color_t { float r,g,b,a; } xge3d_billboard_color_t;
typedef struct xge3d_billboard_uv_t { float u,v,width,height; } xge3d_billboard_uv_t;
typedef struct xge3d_billboard_geometry_t {
    xge3d_vec3_t position;
    float width,height,rotation;
    xge3d_billboard_color_t color;
    xge3d_billboard_uv_t uv;
    int blend,depth_test;
} xge3d_billboard_geometry_t;
/* Return a white unit quad at the origin with full UVs, zero rotation,
 * alpha blending and depth testing enabled. */
XGE_API xge3d_billboard_geometry_t xge3dBillboardGeometryDefault(void);
/* Same persistent queue and validation as BillboardsSet. Each element uses
 * the selected texture, retained by the renderer on successful submission. */
XGE_API int xge3dBillboardsSetGeometry(xge3d_renderer *renderer,
    const xge3d_billboard_geometry_t *items,size_t count,xge3d_texture *texture);
/* The two columns have the same count. A NULL entry uses white. */
XGE_API int xge3dBillboardsSetTexturedGeometry(xge3d_renderer *renderer,
    const xge3d_billboard_geometry_t *items,xge3d_texture *const *textures,size_t count);

typedef struct xge3d_billboard_batch xge3d_billboard_batch;
/* Validate and copy geometry into a CPU-only immutable batch. Up to 65,536
 * rows, the renderer's submission limit. Zero rows creates an empty batch. */
XGE_API int xge3dBillboardBatchCreate(const xge3d_billboard_geometry_t *items,
    size_t count,xge3d_billboard_batch **out);
/* Retain the immutable batch without copying rows. Pair each successful
 * retain with BillboardBatchFree. */
XGE_API int xge3dBillboardBatchAddRef(xge3d_billboard_batch *batch);
/* Returns an independent reference to the same immutable geometry. */
XGE_API int xge3dBillboardBatchShareOwned(xge3d_billboard_batch *batch,xge3d_billboard_batch **out);
/* Drop one batch reference. The final release frees its geometry. NULL
 * is a no-op. */
XGE_API void xge3dBillboardBatchFree(xge3d_billboard_batch *batch);
/* Borrow the immutable rows while holding a batch reference. Both outputs
 * are required; an empty batch returns NULL and zero. */
XGE_API int xge3dBillboardBatchGetGeometry(const xge3d_billboard_batch *batch,
    const xge3d_billboard_geometry_t **items,size_t *count);
/* Copy batch rows to the renderer queue using one texture (NULL for white).
 * The renderer retains the texture for submitted rows, not the batch.
 * An empty batch clears the queue. */
XGE_API int xge3dBillboardsSetBatch(xge3d_renderer *renderer,
    const xge3d_billboard_batch *batch,xge3d_texture *texture);
/* The texture count must equal the batch row count. NULL entries use white.
 * The renderer retains the selected textures on successful submission. */
XGE_API int xge3dBillboardsSetTexturedBatch(xge3d_renderer *renderer,
    const xge3d_billboard_batch *batch,xge3d_texture *const *textures,size_t count);
#endif

#if XGE3D_ENABLE_PARTICLES
typedef struct xge3d_particles xge3d_particles;
typedef struct xge3d_particle_desc_t {
    uint32_t size,capacity,seed;
    float rate,life_min,life_max,speed_min,speed_max,size_start,size_end,spread,drag;
    xge3d_vec3_t position,direction,gravity;
    float color_start[4],color_end[4];
    int columns,rows;float fps; /* Grid sequence; 1x1 disables animation. */
} xge3d_particle_desc_t;
typedef struct xge3d_particle_info_t { uint32_t size,alive;uint64_t emitted,dropped; } xge3d_particle_info_t;
/* Return a size-initialized emitter with capacity 256, seed 1, a rate of
 * 30 particles per second and lifetimes from .5 to 1.5 seconds. */
XGE_API xge3d_particle_desc_t xge3dParticlesDefault(void);
/* CPU-only bounded storage. Deterministic for the same seed and update steps. */
XGE_API int xge3dParticlesCreate(const xge3d_particle_desc_t *desc,xge3d_particles **out);
/* Free the emitter and its live particle storage. Independent billboard
 * snapshots remain valid. NULL is a no-op. */
XGE_API void xge3dParticlesFree(xge3d_particles *particles);
/* Move the emitter for future particles only. Coordinates must be finite
 * and at most 1e12 in magnitude. */
XGE_API int xge3dParticlesSetPosition(xge3d_particles *particles,xge3d_vec3_t position);
/* Emit a burst immediately up to the remaining capacity. Excess particles
 * increase the dropped count without making the call fail. */
XGE_API int xge3dParticlesEmit(xge3d_particles *particles,uint32_t count);
/* emit=0 drains existing particles. dt in [0,1]; integration substeps <=1/60 s. */
XGE_API int xge3dParticlesUpdate(xge3d_particles *particles,float dt,int emit);
/* Set out->size to sizeof(*out). Read the live count and cumulative emitted
 * and dropped totals without resetting them. */
XGE_API int xge3dParticlesInfo(const xge3d_particles *particles,xge3d_particle_info_t *out);
/* Writes caller-owned billboard descriptions, borrowing texture. Short capacity
 * returns required count and BUFFER_TOO_SMALL. Submit to BillboardsSet to retain. */
XGE_API int xge3dParticlesBillboards(const xge3d_particles *particles,xge3d_texture *texture,int blend,
    xge3d_billboard_t *items,size_t capacity,size_t *count);
/* An independent CPU-only snapshot of the live particles. Rows are immutable
 * and valid for as long as a batch reference is held. */
XGE_API int xge3dParticlesCollectBillboards(const xge3d_particles *particles,int blend,
    xge3d_billboard_batch **out);
/* Replaces the renderer's billboards with the current live particles, using
 * its reusable staging storage. The renderer retains the submitted textures.
 * Empty particles clear the list; failure preserves the previous submission. */
XGE_API int xge3dBillboardsSetParticles(xge3d_renderer *renderer,const xge3d_particles *particles,
    int blend,xge3d_texture *texture);
#endif

/* 将 TRS 变换转换为 4x4 仿射矩阵。 */
XGE_API int xge3dTransformMatrix(const xge3d_transform_t *transform, xge3d_mat4_t *out);
/* 按视野角、宽高比和裁剪面构造透视相机。 */
XGE_API int xge3dCameraPerspective(xge3d_camera_t *out, float fov_y, float aspect, float near_z, float far_z);
/* 按视口尺寸和裁剪面构造正交相机。 */
XGE_API int xge3dCameraOrthographic(xge3d_camera_t *out, float width, float height, float near_z, float far_z);
/* 根据观察点、目标和上方向更新相机视图。 */
XGE_API int xge3dCameraLookAt(xge3d_camera_t *camera, xge3d_vec3_t eye, xge3d_vec3_t target, xge3d_vec3_t up);
/* Constructs a view from coordinates relative to the scene origin. The
 * output is unchanged on error. */
XGE_API int xge3dViewLookAt(xge3d_vec3_t eye, xge3d_vec3_t target, xge3d_vec3_t up, xge3d_mat4_t *out);
#endif

#ifdef __cplusplus
}
#endif

#endif /* XGE_H */
