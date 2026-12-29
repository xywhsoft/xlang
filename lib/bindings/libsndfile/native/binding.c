#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif
#include <float.h>
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sndfile.h>

#include "xl_sndfile.h"

typedef struct {
    SNDFILE *file;
    SF_INFO info;
    sf_count_t position;
    int writing;
    int failed;
    void *buffer;
    size_t capacity;
    int elements;
    int pcm;
    unsigned char *data;
    sf_count_t length, cursor, allocated, limit;
    char error[256];
} Stream;

typedef struct {
    int code;
    const char *name;
} Format;

// Resolve real format bits from the upstream header. The historical 1.0.0
// lookup tables used different numbers for several formats and subtypes.
#define F(name) {SF_FORMAT_##name, #name}
static const Format containers[] = {
    F(WAV), F(AIFF), F(AU), F(RAW), F(PAF), F(SVX), F(NIST), F(VOC),
    F(IRCAM), F(W64), F(MAT4), F(MAT5), F(PVF), F(XI), F(HTK), F(SDS),
    F(AVR), F(WAVEX), F(SD2), F(FLAC), F(CAF), F(WVE), F(OGG), F(MPC2K),
    F(RF64), F(MPEG), {0, NULL}
};
static const Format encodings[] = {
    F(PCM_S8), F(PCM_16), F(PCM_24), F(PCM_32), F(PCM_U8), F(FLOAT), F(DOUBLE),
    F(ULAW), F(ALAW), F(IMA_ADPCM), F(MS_ADPCM), F(GSM610), F(VOX_ADPCM),
    F(NMS_ADPCM_16), F(NMS_ADPCM_24), F(NMS_ADPCM_32), F(G721_32), F(G723_24),
    F(G723_40), F(DWVW_12), F(DWVW_16), F(DWVW_24), F(DWVW_N), F(DPCM_8),
    F(DPCM_16), F(VORBIS), F(OPUS), F(ALAC_16), F(ALAC_20), F(ALAC_24),
    F(ALAC_32), F(MPEG_LAYER_I), F(MPEG_LAYER_II), F(MPEG_LAYER_III), {0, NULL}
};
#undef F

static int code_for(const Format *entries, const char *name) {
    for (; entries->name; ++entries) {
        const char *a = entries->name, *b = name;
        while (*a && *b && *a == (*b >= 'a' && *b <= 'z' ? *b - 'a' + 'A' : *b)) {
            ++a;
            ++b;
        }
        if (!*a && !*b) return entries->code;
    }
    return 0;
}

static const char *name_for(const Format *entries, int code) {
    for (; entries->name; ++entries)
        if (entries->code == code) return entries->name;
    return "Unknown";
}

int xl_snd_format(const char *container, const char *encoding, int rate, int channels) {
    if (!container || !encoding || rate < 1 || channels < 1) return 0;
    int major = code_for(containers, container);
    int sub = code_for(encodings, encoding);
    if (!major || !sub) return 0;
    SF_INFO info = {0};
    info.samplerate = rate;
    info.channels = channels;
    info.format = major | sub;
    return sf_format_check(&info) ? info.format : 0;
}

static int fail(Stream *s, const char *reason) {
    if (!s->failed) {
        snprintf(s->error, sizeof(s->error), "%s", reason ? reason : "Audio I/O failed");
        s->failed = 1;
    }
    return -1;
}

static SNDFILE *open_path(const char *path, int mode, SF_INFO *info) {
#ifdef _WIN32
    int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, NULL, 0);
    if (!n) return NULL;
    wchar_t *wide = malloc((size_t)n * sizeof(*wide));
    if (!wide) return NULL;
    SNDFILE *file = NULL;
    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, wide, n))
        file = sf_wchar_open(wide, mode, info);
    free(wide);
    return file;
#else
    return sf_open(path, mode, info);
#endif
}

// Keep the virtual file cursor in bytes, independently of the frame position.
// The stream owns both the compressed data and the decoded sample buffer.
enum { MEMORY_LIMIT = 512 * 1024 * 1024 };

static sf_count_t memory_length(void *user) {
    return ((Stream *)user)->length;
}

static sf_count_t memory_tell(void *user) {
    return ((Stream *)user)->cursor;
}

static sf_count_t memory_seek(sf_count_t offset, int whence, void *user) {
    Stream *s = user;
    sf_count_t base;
    switch (whence) {
        case SEEK_SET: base = 0; break;
        case SEEK_CUR: base = s->cursor; break;
        case SEEK_END: base = s->length; break;
        default: return -1;
    }
    // Check before adding untrusted offsets. Writers may leave a gap to
    // backfill a header, but a seek by itself must not extend the file.
    if (offset < -base || offset > s->limit - base) return -1;
    s->cursor = base + offset;
    return s->cursor;
}

static sf_count_t memory_read(void *dst, sf_count_t count, void *user) {
    Stream *s = user;
    if (s->failed || count <= 0 || s->cursor >= s->length) return 0;
    if (count > s->length - s->cursor) count = s->length - s->cursor;
    memcpy(dst, s->data + s->cursor, (size_t)count);
    s->cursor += count;
    return count;
}

static sf_count_t memory_write(const void *src, sf_count_t count, void *user) {
    Stream *s = user;
    if (!s->writing || s->failed || count <= 0) return 0;
    if (count > s->limit - s->cursor) {
        fail(s, "Audio output exceeds the memory limit");
        return 0;
    }
    sf_count_t end = s->cursor + count;
    if (end > s->allocated) {
        sf_count_t capacity = s->allocated ? s->allocated * 2 : 4096;
        if (capacity < end) capacity = end;
        if (capacity > s->limit) capacity = s->limit;
        unsigned char *next = realloc(s->data, (size_t)capacity);
        if (!next) {
            fail(s, "Cannot grow audio output");
            return 0;
        }
        s->allocated = capacity;
        s->data = next;
    }
    if (s->cursor > s->length)
        memset(s->data + s->length, 0, (size_t)(s->cursor - s->length));
    memcpy(s->data + s->cursor, src, (size_t)count);
    s->cursor = end;
    if (s->length < end) s->length = end;
    return count;
}

static SF_VIRTUAL_IO memory_io = {
    memory_length, memory_seek, memory_read, memory_write, memory_tell
};

static Stream *new_stream(int writing, int format, int rate, int channels) {
    Stream *s = calloc(1, sizeof(*s));
    if (!s) return NULL;
    s->writing = writing;
    s->info.format = format;
    s->info.samplerate = rate;
    s->info.channels = channels;
    return s;
}

static Stream *start_stream(Stream *s, const char *path) {
    int mode = s->writing ? SFM_WRITE : SFM_READ;
    s->file = path ? open_path(path, mode, &s->info)
                   : sf_open_virtual(&memory_io, mode, &s->info, s);
    if (!s->file) fail(s, sf_strerror(NULL));
    else if (s->info.channels < 1 || s->info.samplerate < 1 || s->info.frames < 0)
        fail(s, "Invalid audio stream parameters");
    else if (s->writing) {
        sf_command(s->file, SFC_SET_CLIPPING, NULL, SF_TRUE);
        sf_command(s->file, SFC_SET_SCALE_INT_FLOAT_WRITE, NULL, SF_TRUE);
    }
    return s;
}

void *xl_snd_open(const char *path, int writing, int format, int rate, int channels) {
    if (!path || !*path) return NULL;
    Stream *s = new_stream(writing, format, rate, channels);
    return s ? start_stream(s, path) : NULL;
}

void *xl_snd_input(const char *data, size_t size, int format, int rate, int channels) {
    if (!data || !size || size > MEMORY_LIMIT) return NULL;
    Stream *s = new_stream(0, format, rate, channels);
    if (!s) return NULL;
    s->data = malloc(size);
    if (!s->data) {
        free(s);
        return NULL;
    }
    memcpy(s->data, data, size);
    s->length = s->limit = (sf_count_t)size;
    return start_stream(s, NULL);
}

void *xl_snd_output(int format, int rate, int channels, int limit) {
    if (limit <= 0 || limit > MEMORY_LIMIT) return NULL;
    Stream *s = new_stream(1, format, rate, channels);
    if (!s) return NULL;
    s->limit = limit;
    return start_stream(s, NULL);
}

// Finalization may write headers or flush a delayed encoder. Never expose
// partially written bytes, including when an error occurs only in sf_close.
int xl_snd_finish(void *handle) {
    Stream *s = handle;
    if (!s || !s->file || !s->writing || !s->limit) return 0;
    int result = sf_close(s->file);
    s->file = NULL;
    if (result != 0) fail(s, "Cannot finish audio stream");
    return !s->failed;
}

xbytesview xl_snd_bytes(void *handle) {
    Stream *s = handle;
    xbytesview result = {NULL, 0};
    if (s && s->writing && s->limit && !s->file && !s->failed) {
        result.Data = s->data;
        result.Size = (size_t)s->length;
    }
    return result;
}

int xl_snd_close(void *handle) {
    Stream *s = handle;
    if (!s) return 1;
    int result = s->file ? sf_close(s->file) : 0;
    int ok = !s->failed && result == 0;
    free(s->buffer);
    free(s->data);
    free(s);
    return ok;
}

long long xl_snd_value(void *handle, int key) {
    Stream *s = handle;
    if (!s || !s->file || s->failed) return -1;
    switch (key) {
        case 0: return s->info.samplerate;
        case 1: return s->info.channels;
        case 2: return s->writing ? s->position : s->info.frames;
        case 3: return s->position;
        case 4: return s->info.seekable;
        case 5: return s->info.format;
        default: return -1;
    }
}

xstrview xl_snd_text(void *handle, int field) {
    Stream *s = handle;
    const char *text = NULL;
    if (s && field == 0) text = s->error;
    else if (s && s->file) {
        if (field == -1) text = name_for(containers, s->info.format & SF_FORMAT_TYPEMASK);
        else if (field == -2) text = name_for(encodings, s->info.format & SF_FORMAT_SUBMASK);
        else text = sf_get_string(s->file, field);
    }
    xstrview result = {text ? text : "", text ? strlen(text) : 0};
    return result;
}

int xl_snd_tag(void *handle, int key, const char *value) {
    Stream *s = handle;
    return s && s->file && s->writing && !s->failed && s->position == 0 && value &&
           sf_set_string(s->file, key, value) == 0;
}

long long xl_snd_seek(void *handle, long long offset, int whence) {
    Stream *s = handle;
    if (!s || !s->file || s->failed || s->writing || !s->info.seekable || whence < 0 || whence > 2)
        return -1;
    sf_count_t base = whence == 0 ? 0 : whence == 1 ? s->position : s->info.frames;
    if (offset < -base || offset > s->info.frames - base) return -1;
    sf_count_t pos = sf_seek(s->file, base + offset, SEEK_SET);
    if (pos < 0) return fail(s, sf_strerror(s->file));
    s->position = pos;
    return pos;
}

static int reserve(Stream *s, size_t bytes) {
    if (s->capacity >= bytes) return 1;
    void *next = realloc(s->buffer, bytes);
    if (!next) return 0;
    s->capacity = bytes;
    s->buffer = next;
    return 1;
}

static int is_float(const Stream *s) {
    int type = s->info.format & SF_FORMAT_SUBMASK;
    return type == SF_FORMAT_FLOAT || type == SF_FORMAT_DOUBLE;
}

int xl_snd_read(void *handle, int frames, int pcm) {
    Stream *s = handle;
    if (!s || !s->file || s->writing || s->failed || frames <= 0) return -1;
    s->elements = 0;
    s->pcm = pcm;
    sf_count_t remaining = s->info.frames - s->position;
    if (remaining <= 0) return 0;
    if (frames > remaining) frames = (int)remaining;
    if (frames > INT_MAX / s->info.channels) return fail(s, "Audio block too large");
    int count = frames * s->info.channels;
    int direct = pcm && !is_float(s);
    if (!reserve(s, (size_t)count * (direct ? sizeof(short) : sizeof(double))))
        return fail(s, "Cannot allocate audio block");
    sf_count_t n = direct ? sf_readf_short(s->file, s->buffer, frames)
                          : sf_readf_double(s->file, s->buffer, frames);
    if (n < 0 || n > frames || sf_error(s->file)) return fail(s, sf_strerror(s->file));
    s->elements = (int)n * s->info.channels;
    if (!direct) {
        for (int i = 0; i < s->elements; ++i) {
            double x = ((double *)s->buffer)[i];
            if (!isfinite(x)) return fail(s, "Non-finite sample in audio file");
            if (pcm) {
                short sample = x <= -1 ? -32768 : x >= 32767.0 / 32768 ? 32767 : (short)lrint(x * 32768);
                memcpy((char *)s->buffer + (size_t)i * sizeof(short), &sample, sizeof(short));
            }
        }
    }
    s->position += n;
    return s->elements;
}

xbytesview xl_snd_pcm(void *handle) {
    Stream *s = handle;
    xbytesview result = {NULL, 0};
    if (s && s->pcm && !s->failed && s->elements) {
        result.Data = s->buffer;
        result.Size = (size_t)s->elements * sizeof(short);
    }
    return result;
}

double xl_snd_sample(void *handle, int index) {
    Stream *s = handle;
    if (!s || s->pcm || index < 0 || index >= s->elements) return 0;
    return ((double *)s->buffer)[index];
}

static int written(Stream *s, sf_count_t n, int frames) {
    if (s->failed || n != frames || sf_error(s->file)) return fail(s, "Audio write failed or incomplete");
    s->position += n;
    return frames;
}

int xl_snd_write_pcm(void *handle, const char *data, size_t size) {
    Stream *s = handle;
    if (!s || !s->file || !s->writing || s->failed || !data || !size ||
        size % (sizeof(short) * s->info.channels) || size / sizeof(short) > INT_MAX) return -1;
    int frames = (int)(size / sizeof(short)) / s->info.channels;
    // libsndfile 1.2.2's stereo MP3 short writer copies a sample count as
    // bytes. Use the interleaved int path, preserving all signed PCM16 bits.
    if (s->info.channels == 2 && (s->info.format & SF_FORMAT_SUBMASK) == SF_FORMAT_MPEG_LAYER_III) {
        size_t count = size / sizeof(short);
        if (!reserve(s, count * sizeof(int))) return fail(s, "Cannot allocate MP3 block");
        int *expanded = s->buffer;
        for (size_t i = 0; i < count; ++i) {
            short value;
            memcpy(&value, data + i * sizeof(short), sizeof(short));
            expanded[i] = value * 65536;
        }
        return written(s, sf_writef_int(s->file, expanded, frames), frames);
    }
    if (!reserve(s, size)) return fail(s, "Cannot allocate PCM block");
    memcpy(s->buffer, data, size);
    return written(s, sf_writef_short(s->file, s->buffer, frames), frames);
}

int xl_snd_write_samples(void *handle, const double *samples, int count) {
    Stream *s = handle;
    if (!s || !s->file || !s->writing || s->failed || !samples ||
        count <= 0 || count % s->info.channels) return -1;
    int frames = count / s->info.channels;
    return written(s, sf_writef_double(s->file, samples, frames), frames);
}
