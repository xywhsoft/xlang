/* Windows x64 reference provider for the optional RapidOCR C ABI. */
#include <windows.h>
#include <stdint.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "xrt.h"
#include "rapidocr.h"
#include "rapidocr_json_private.h"
#include "rapidocr_xlang_c_api.h"
#include "opencv.h"
#include "onnxruntime.h"

#define PUBLIC __declspec(dllexport)

typedef struct {
    void *det, *cls, *rec, *charset;
    int limit, rec_width, minimum;
    bool dilation, filter;
    double threshold, box_threshold, unclip, cls_threshold;
    bool use_det, use_cls, use_rec;
} Engine;

typedef struct {
    char *source, *boxes, *json, *text, *txts, *scores;
    double elapsed;
} Output;

/* Copy diagnostics before subsequent backend calls can invalidate them. */
static _Thread_local char diagnostic[512];

static void fail(const char *stage, const char *message)
{
    snprintf(diagnostic, sizeof(diagnostic), "%s%s%s", stage,
        message && *message ? ": " : "", message ? message : "");
}

PUBLIC const char *rapidocr_xl_last_error(void)
{
    return diagnostic;
}

PUBLIC int rapidocr_xl_available(void)
{
    diagnostic[0] = 0;
    if (!opencv_available_native()) fail("OpenCV unavailable", opencv_last_error_native());
    else if (!ort_available_native()) fail("ONNX Runtime unavailable", ort_last_error_native());
    return diagnostic[0] == 0;
}

/* Resolve explicit paths relative to the JSON file, defaults relative to model_dir. */
static char *path_field(const xvalue *obj, const char *key, const char *parent,
    const char *fallback_dir, const char *fallback)
{
    xstrview text;
    char *name, *path;
    if (!obj || !xrtValueObjectHas(obj, xrtStrView(key))) {
        if (!fallback) return rapidocr_extlib_path_native("models");
        return xrtPathJoin(fallback_dir, fallback);
    }
    if (!xrtValueGetString(xrtValueObjectGet(obj, xrtStrView(key)), &text) ||
        !text.Size || memchr(text.Data, 0, text.Size)) return NULL;
    name = xrtStrDupView(text);
    if (!name || xrtPathIsAbs(name)) return name;
    path = xrtPathJoin(parent, name);
    xrtFree(name);
    return path;
}

static bool read_int(const xvalue *root, const char *key, int minimum, int maximum, int *out)
{
    int64 value;
    if (!xrtValueObjectHas(root, xrtStrView(key))) return true;
    if (!xrtValueGetInt(xrtValueObjectGet(root, xrtStrView(key)), &value) ||
        value < minimum || value > maximum) return false;
    *out = (int)value;
    return true;
}

static bool read_flag(const xvalue *root, const char *key, bool *out)
{
    return !xrtValueObjectHas(root, xrtStrView(key)) ||
        xrtValueGetBool(xrtValueObjectGet(root, xrtStrView(key)), out);
}

static void free_engine(Engine *engine)
{
    if (!engine) return;
    if (engine->charset) rapidocr_charset_release_native(engine->charset);
    if (engine->rec) ort_session_release_native(engine->rec);
    if (engine->cls) ort_session_release_native(engine->cls);
    if (engine->det) ort_session_release_native(engine->det);
    xrtFree(engine);
}

PUBLIC void rapidocr_xl_release(RapidOCRHandle handle)
{
    free_engine(handle);
}

/* Each engine owns three sessions and one immutable dictionary snapshot. */
PUBLIC RapidOCRHandle rapidocr_xl_create(const char *config_path)
{
    static const char *keys[] = {"det_model_path", "cls_model_path", "rec_model_path", "keys_path"};
    static const char *names[] = {"ch_PP-OCRv4_det_infer.onnx", "ch_ppocr_mobile_v2.0_cls_infer.onnx",
        "ch_PP-OCRv4_rec_infer.onnx", "ppocr_keys_v1.txt"};
    char *parent = NULL, *models = NULL, *paths[4] = {0};
    xvalue *config = NULL;
    Engine *e = NULL;
    int height = 48;
    bool word_boxes = false;
    if (!rapidocr_xl_available()) return NULL;
    e = xrtMalloc(sizeof(*e));
    if (!e) {
        fail("engine allocation failed", NULL);
        return NULL;
    }
    *e = (Engine){.limit = 736, .rec_width = 320, .minimum = 3, .dilation = true,
        .filter = true, .threshold = 0.3, .box_threshold = 0.5, .unclip = 1.6,
        .cls_threshold = 0.9, .use_det = true, .use_cls = true, .use_rec = true};
    if (config_path && config_path[0]) {
        size_t n = 0;
        bytes data = xrtFileReadAllLimit(config_path, 65536, &n);
        if (data) config = xrtJsonParse((xstrview){(const char *)data, n});
        xrtFree(data);
        parent = xrtPathParent(config_path);
        if (!parent || xrtValueType(config) != XVALUE_OBJECT ||
            !read_flag(config, "use_det", &e->use_det) ||
            !read_flag(config, "use_rec", &e->use_rec) ||
            !read_flag(config, "use_cls", &e->use_cls) ||
            !read_flag(config, "return_word_box", &word_boxes) || word_boxes ||
            !read_int(config, "det_limit_side_len", 32, 2048, &e->limit) ||
            !read_int(config, "rec_img_h", 48, 48, &height) ||
            !read_int(config, "rec_img_w", 1, 2048, &e->rec_width)) {
            fail("cannot read or unsupported OCR configuration", NULL);
            goto done;
        }
    }
    models = path_field(config, "model_dir", parent, NULL, NULL);
    if (!models) {
        fail("invalid model_dir", NULL);
        goto done;
    }
    for (int i = 0; i < 4; ++i) {
        paths[i] = path_field(config, keys[i], parent, models, names[i]);
        if (!paths[i] || !xrtPathExists(paths[i])) {
            fail("invalid or missing model resource", keys[i]);
            goto done;
        }
    }
    e->charset = rapidocr_charset_open_native(paths[3]);
    if (!e->charset) {
        fail("cannot read OCR dictionary", rapidocr_last_error_native());
        goto done;
    }
    e->det = ort_session_create_native(paths[0], NULL);
    if (e->det) e->cls = ort_session_create_native(paths[1], NULL);
    if (e->cls) e->rec = ort_session_create_native(paths[2], NULL);
    if (!e->rec) fail("cannot open OCR model", ort_last_error_native());
done:
    xrtValueRelease(config);
    xrtFree(parent);
    xrtFree(models);
    for (int i = 0; i < 4; ++i) xrtFree(paths[i]);
    if (diagnostic[0]) {
        free_engine(e);
        return NULL;
    }
    return e;
}


/* Optional extension. Invalid changes leave all previous settings in effect. */
PUBLIC int rapidocr_xl_set_option(RapidOCRHandle handle, const char *key, double a, double b)
{
    Engine *e = handle;
    diagnostic[0] = 0;
    if (e && key && isfinite(a) && isfinite(b)) {
        if (!strcmp(key, "det_threshold") && a > 0) e->threshold = a;
        else if (!strcmp(key, "box_thresh") && a >= 0) e->box_threshold = a;
        else if (!strcmp(key, "unclip_ratio") && a > 0 && a <= 100) e->unclip = a;
        else if (!strcmp(key, "cls_thresh") && a >= 0) e->cls_threshold = a;
        else if (!strcmp(key, "det_use_dilation") && (a == 0 || a == 1)) e->dilation = a != 0;
        else if (!strcmp(key, "small_box_filter") && (a == 0 || a == 1) &&
            b >= 1 && b <= 65535 && floor(b) == b) {
            e->filter = a != 0;
            e->minimum = (int)b;
        } else if (!strcmp(key, "cls_image_shape") && a == 192 && b == 48) {
            /* The packaged direction classifier has this input size. */
        } else if (!strcmp(key, "rec_image_shape") && a >= 1 && a <= 2048 &&
            floor(a) == a && b == 48) e->rec_width = (int)a;
        else {
            fail("unsupported OCR option or value", key);
            return 0;
        }
        return 1;
    }
    fail("invalid OCR option", NULL);
    return 0;
}

/* The public ONNX adapter returns an owned result. It does not retain the tensor. */
static void *run(void *session, void *image, const char *phase)
{
    void *tensor = ort_tensor_from_opencv_native(image, 0.0039215689,
        0.5, 0.5, 0.5, 0.5, 0.5, 0.5);
    void *result = tensor ? ort_session_run_tensor_fast_native(session, "x", tensor, "[]") : NULL;
    if (!result) fail(phase, ort_last_error_native());
    if (tensor) ort_tensor_release_native(tensor);
    return result;
}

/* Apply the same short-side resize and 32-pixel rounding as the XLang pipeline.
   Check the DB postprocessor's capacity before allocating the detector tensor. */
static char *detect(Engine *engine, void *image)
{
    int w = opencv_width_native(image), h = opencv_height_native(image);
    int side = w < h ? w : h;
    int64 width = w, height = h;
    if (side < engine->limit) {
        width = width * engine->limit / side;
        height = height * engine->limit / side;
    }
    width = (width + 16) / 32 * 32;
    height = (height + 16) / 32 * 32;
    if (width < 32 || height < 32 || width > RAPIDOCR_MAX_TENSOR_CELLS / height) {
        fail("detector dimensions exceed the output limit", NULL);
        return NULL;
    }
    void *resized = opencv_resize_native(image, (int)width, (int)height);
    if (!resized) {
        fail("detector resize failed", opencv_last_error_native());
        return NULL;
    }
    void *result = run(engine->det, resized, "detector inference failed");
    opencv_release_native(resized);
    if (!result) return NULL;
    char *boxes = rapidocr_det_boxes_from_result_db_native(result, w, h, engine->threshold,
        engine->box_threshold, engine->unclip, engine->dilation, engine->minimum, engine->filter);
    if (!boxes) fail("detector postprocess failed", rapidocr_last_error_native());
    ort_result_release_native(result);
    return boxes;
}

/* Scale to height 48 and pad the right edge with the model's midpoint colour. */
static void *padded(void *image, int minimum, int maximum)
{
    int w = opencv_width_native(image), h = opencv_height_native(image);
    if (w <= 0 || h <= 0) return NULL;
    int64 width = ((int64)w * 48 + h - 1) / h;
    int scaled = width < maximum ? (int)width : maximum;
    void *resized = opencv_resize_native(image, scaled, 48);
    if (!resized || scaled >= minimum) return resized;
    void *out = opencv_copy_make_border_native(resized, 0, 0, 0, minimum - scaled, 0,
        127.5, 127.5, 127.5, 0);
    opencv_release_native(resized);
    return out;
}

/* Independent crops keep C inference memory bounded regardless of box count. */
static char *read_line(Engine *e, void *crop, int classify)
{
    void *rotated = NULL, *input = NULL, *result = NULL;
    char *label = NULL, *text = NULL;
    if (classify) {
        input = padded(crop, 192, 192);
        if (!input) goto done;
        result = run(e->cls, input, "classifier inference failed");
        if (!result) goto done;
        label = rapidocr_cls_decode_result_native(result);
        if (!label) {
            fail("classifier decode failed", rapidocr_last_error_native());
            goto done;
        }
        ort_result_release_native(result);
        result = NULL;
        opencv_release_native(input);
        input = NULL;
        if (rapidocr_cls_should_rotate_native(label, e->cls_threshold)) {
            rotated = opencv_rotate180_native(crop);
            if (!rotated) goto done;
        }
    }
    input = padded(rotated ? rotated : crop, e->rec_width, 2048);
    if (!input) goto done;
    result = run(e->rec, input, "recognizer inference failed");
    if (!result) goto done;
    text = rapidocr_rec_decode_result_at_charset_native(result, e->charset, 0);
    if (!text) fail("recognizer decode failed", rapidocr_last_error_native());
done:
    if (!text && !diagnostic[0]) fail("cannot prepare OCR crop", opencv_last_error_native());
    if (result) ort_result_release_native(result);
    if (input) opencv_release_native(input);
    if (rotated) opencv_release_native(rotated);
    xrtFree(label);
    return text;
}

static bool append(xbuffer *b, const char *text, size_t size)
{
    return size <= RAPIDOCR_MAX_JSON_BYTES && b->Size <= RAPIDOCR_MAX_JSON_BYTES - size &&
        xrtBufferAppend(b, (xbytesview){(const unsigned char *)text, size});
}

/* Build the recognition array transactionally. A bad crop fails the whole call. */
static char *recognize(Engine *e, void *image, const char *boxes, int det, int cls)
{
    xbuffer records = {0};
    char *complete = NULL;
    void *geometry = rapidocr_boxes_open_native(boxes);
    if (!geometry) {
        fail("invalid detector geometry", rapidocr_last_error_native());
        return NULL;
    }
    int count = rapidocr_boxes_count_handle_native(geometry);
    if (count < 0 || !xrtBufferInit(&records) || !xrtBufferAppendByte(&records, '[')) goto done;
    for (int i = 0; i < count; ++i) {
        void *crop = image;
        if (det) {
            double p[8];
            for (int j = 0; j < 8; ++j) p[j] = rapidocr_boxes_coord_native(geometry, i, j);
            crop = opencv_perspective_crop_native(image, p[0], p[1], p[2], p[3],
                p[4], p[5], p[6], p[7]);
            if (!crop) {
                fail("perspective crop failed", opencv_last_error_native());
                goto done;
            }
        }
        char *one = read_line(e, crop, cls);
        if (det) opencv_release_native(crop);
        if (!one) goto done;
        bool ok = (!i || xrtBufferAppendByte(&records, ',')) && append(&records, one, strlen(one));
        xrtFree(one);
        if (!ok) goto done;
    }
    if (append(&records, "]", 1) && xrtBufferAppendByte(&records, 0))
        complete = (char *)xrtBufferTake(&records, NULL, NULL);
done:
    if (!complete && !diagnostic[0]) fail("recognition result too large or out of memory", NULL);
    xrtBufferUnit(&records);
    rapidocr_boxes_release_native(geometry);
    return complete;
}

/* Derive all borrowed strings from the same serialized output. */
static bool unpack(Output *out)
{
    xvalue *obj = xrtJsonParse(xrtStrView(out->json));
    xvalue *texts = obj ? xrtValueObjectGet(obj, xrtStrView("txts")) : NULL;
    xvalue *scores = obj ? xrtValueObjectGet(obj, xrtStrView("scores")) : NULL;
    xbuffer lines = {0};
    bool ok = false;
    if (xrtValueType(texts) != XVALUE_ARRAY || xrtValueType(scores) != XVALUE_ARRAY ||
        xrtValueCount(texts) != xrtValueCount(scores) || !xrtBufferInit(&lines)) goto done;
    out->txts = xrtJsonStringify(texts, false, NULL);
    out->scores = xrtJsonStringify(scores, false, NULL);
    if (!out->txts || !out->scores) goto done;
    for (size_t i = 0; i < xrtValueCount(texts); ++i) {
        xstrview word;
        if (!xrtValueGetString(xrtValueArrayGet(texts, i), &word)) goto done;
        if (word.Size && ((lines.Size && !xrtBufferAppendByte(&lines, '\n')) ||
            !append(&lines, word.Data, word.Size))) goto done;
    }
    if (!xrtBufferAppendByte(&lines, 0)) goto done;
    out->text = (char *)xrtBufferTake(&lines, NULL, NULL);
    ok = out->text != NULL;
done:
    xrtBufferUnit(&lines);
    xrtValueRelease(obj);
    return ok;
}

PUBLIC void rapidocr_xl_output_release(RapidOCROutput output)
{
    Output *out = output;
    if (!out) return;
    xrtFree(out->text);
    xrtFree(out->txts);
    xrtFree(out->scores);
    xrtFree(out->json);
    xrtFree(out->boxes);
    xrtFree(out->source);
    xrtFree(out);
}

/* The engine and outputs have independent lifetimes. No pixels are retained. */
PUBLIC RapidOCROutput rapidocr_xl_call(RapidOCRHandle handle, const char *path,
    int use_det, int use_cls, int use_rec, int return_word_box)
{
    Engine *e = handle;
    Output *out = NULL;
    char *records = NULL;
    LARGE_INTEGER start, end, frequency;
    diagnostic[0] = 0;
    if (!e || !path || !*path || return_word_box) {
        fail(return_word_box ? "word boxes are unsupported" : "invalid engine or image path", NULL);
        return NULL;
    }
    int det = use_det && e->use_det, rec = use_rec && e->use_rec;
    if (!det && !rec) {
        fail("select detection or recognition", NULL);
        return NULL;
    }
    QueryPerformanceFrequency(&frequency);
    QueryPerformanceCounter(&start);
    void *image = opencv_imread_native(path, 1);
    if (!image) {
        fail("cannot open OCR image", path);
        return NULL;
    }
    int w = opencv_width_native(image), h = opencv_height_native(image);
    if (w <= 0 || h <= 0) {
        fail("cannot open OCR image", path);
        goto finish;
    }
    out = xrtMalloc(sizeof(*out));
    if (!out) goto finish;
    *out = (Output){0};
    out->source = xrtStrDup(path);
    if (!out->source) goto finish;
    if (det) {
        out->boxes = detect(e, image);
    } else {
        RapidJsonBox full = {{0, 0, w, 0, w, h, 0, h}, 1.0, 0};
        out->boxes = rapidocr_boxes_json_encode(&full, 1);
    }
    if (!out->boxes) goto finish;
    if (rec) {
        records = recognize(e, image, out->boxes, det, use_cls && e->use_cls);
        if (!records) goto finish;
    }
    QueryPerformanceCounter(&end);
    out->elapsed = (double)(end.QuadPart - start.QuadPart) / (double)frequency.QuadPart;
    out->json = rapidocr_assemble_result_list_native(out->boxes, rec ? records : "[]", out->elapsed);
    if (!out->json || !unpack(out)) goto finish;
    xrtFree(records);
    opencv_release_native(image);
    return out;
finish:
    if (!diagnostic[0]) fail("could not construct OCR output", NULL);
    xrtFree(records);
    opencv_release_native(image);
    rapidocr_xl_output_release(out);
    return NULL;
}

PUBLIC int rapidocr_xl_output_ok(RapidOCROutput output) { return output != NULL; }
PUBLIC const char *rapidocr_xl_output_json(RapidOCROutput p) { return p ? ((Output *)p)->json : NULL; }
PUBLIC const char *rapidocr_xl_output_text(RapidOCROutput p) { return p ? ((Output *)p)->text : NULL; }
PUBLIC const char *rapidocr_xl_output_boxes(RapidOCROutput p) { return p ? ((Output *)p)->boxes : NULL; }
PUBLIC const char *rapidocr_xl_output_txts(RapidOCROutput p) { return p ? ((Output *)p)->txts : NULL; }
PUBLIC const char *rapidocr_xl_output_scores(RapidOCROutput p) { return p ? ((Output *)p)->scores : NULL; }
PUBLIC const char *rapidocr_xl_output_word_results(RapidOCROutput p) { return p ? "[]" : NULL; }
PUBLIC const char *rapidocr_xl_output_elapse_list(RapidOCROutput p) { return p ? "[]" : NULL; }
PUBLIC double rapidocr_xl_output_elapse(RapidOCROutput p) { return p ? ((Output *)p)->elapsed : 0; }

PUBLIC int rapidocr_xl_output_vis(RapidOCROutput output, const char *save_path)
{
    Output *out = output;
    diagnostic[0] = 0;
    if (out && rapidocr_vis_image_native(out->source, out->boxes, save_path)) return 1;
    fail("visualization failed", out ? rapidocr_last_error_native() : NULL);
    return 0;
}
