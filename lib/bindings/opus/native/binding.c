#include <limits.h>
#include <stdlib.h>
#include <string.h>

#include "opus.h"
#include "xl_opus.h"

enum { MAX_SAMPLES = 5760, MAX_CHANNELS = 2, PACKET_BUFFER = 4000 };

typedef struct {
    OpusEncoder *encoder;
    OpusDecoder *decoder;
    int rate;
    int channels;
    size_t size;
    union {
        unsigned char packet[PACKET_BUFFER];
        opus_int16 pcm[MAX_SAMPLES * MAX_CHANNELS];
    } output;
} Codec;

void *xl_opus_encoder(int rate, int channels, int application) {
    Codec *c = calloc(1, sizeof(*c));
    if (!c) return NULL;
    int err;
    c->encoder = opus_encoder_create(rate, channels, application, &err);
    if (!c->encoder) {
        free(c);
        return NULL;
    }
    if (opus_encoder_ctl(c->encoder, OPUS_SET_LSB_DEPTH(16)) != OPUS_OK) {
        opus_encoder_destroy(c->encoder);
        free(c);
        return NULL;
    }
    c->rate = rate;
    c->channels = channels;
    return c;
}

void *xl_opus_decoder(int rate, int channels) {
    Codec *c = calloc(1, sizeof(*c));
    if (!c) return NULL;
    int err;
    c->decoder = opus_decoder_create(rate, channels, &err);
    if (!c->decoder) {
        free(c);
        return NULL;
    }
    c->rate = rate;
    c->channels = channels;
    return c;
}

void xl_opus_close(void *handle) {
    Codec *c = handle;
    if (!c) return;
    if (c->encoder) opus_encoder_destroy(c->encoder);
    if (c->decoder) opus_decoder_destroy(c->decoder);
    free(c);
}

int xl_opus_reset(void *handle) {
    Codec *c = handle;
    if (!c) return OPUS_INVALID_STATE;
    c->size = 0;
    return c->encoder ? opus_encoder_ctl(c->encoder, OPUS_RESET_STATE)
                      : opus_decoder_ctl(c->decoder, OPUS_RESET_STATE);
}

int xl_opus_set(void *handle, int option, int value) {
    Codec *c = handle;
    if (!c || !c->encoder) return OPUS_INVALID_STATE;
    switch (option) {
        case 0: return opus_encoder_ctl(c->encoder, OPUS_SET_BITRATE(value));
        case 1: return opus_encoder_ctl(c->encoder, OPUS_SET_COMPLEXITY(value));
        case 2: return opus_encoder_ctl(c->encoder, OPUS_SET_VBR(value));
        case 3: return opus_encoder_ctl(c->encoder, OPUS_SET_INBAND_FEC(value));
        case 4: return opus_encoder_ctl(c->encoder, OPUS_SET_PACKET_LOSS_PERC(value));
        case 5: return opus_encoder_ctl(c->encoder, OPUS_SET_DTX(value));
        default: return OPUS_BAD_ARG;
    }
}

long long xl_opus_get(void *handle, int option) {
    Codec *c = handle;
    if (!c) return OPUS_INVALID_STATE;
    int err;
    if (option == 0) {
        opus_uint32 range = 0;
        err = c->encoder ? opus_encoder_ctl(c->encoder, OPUS_GET_FINAL_RANGE(&range))
                         : opus_decoder_ctl(c->decoder, OPUS_GET_FINAL_RANGE(&range));
        return err == OPUS_OK ? (long long)range : err;
    }
    if (!c->encoder) return OPUS_INVALID_STATE;
    opus_int32 value = 0;
    if (option == 1) err = opus_encoder_ctl(c->encoder, OPUS_GET_LOOKAHEAD(&value));
    else if (option == 2) err = opus_encoder_ctl(c->encoder, OPUS_GET_BITRATE(&value));
    else return OPUS_BAD_ARG;
    return err == OPUS_OK ? value : err;
}

int xl_opus_encode(void *handle, const char *data, size_t size) {
    Codec *c = handle;
    if (!c || !c->encoder) return OPUS_INVALID_STATE;
    c->size = 0;
    // xlang bytes have no alignment guarantee. These x64 builds use signed PCM16LE.
    opus_int16 pcm[2880 * MAX_CHANNELS];
    if (!data || !size || size > sizeof(pcm) || size % (sizeof(*pcm) * c->channels))
        return OPUS_BAD_ARG;
    int samples = (int)(size / (sizeof(*pcm) * c->channels));
    if (samples > c->rate * 60 / 1000) return OPUS_BAD_ARG;
    memcpy(pcm, data, size);
    int n = opus_encode(c->encoder, pcm, samples, c->output.packet, PACKET_BUFFER);
    if (n < 0) return n;
    c->size = (size_t)n;
    return OPUS_OK;
}

int xl_opus_info(const char *data, size_t size, int rate, int field) {
    if (!data || !size || size > INT_MAX) return OPUS_INVALID_PACKET;
    const unsigned char *packet = (const unsigned char *)data;
    const unsigned char *parts[48];
    opus_int16 lengths[48];
    int count = opus_packet_parse(packet, (opus_int32)size, NULL, parts, lengths, NULL);
    if (count < 0) return count;
    switch (field) {
        case 0: return opus_packet_get_nb_samples(packet, (opus_int32)size, rate);
        case 1: return opus_packet_get_nb_channels(packet);
        case 2: return opus_packet_get_bandwidth(packet);
        case 3: return count;
        case 4: return opus_packet_has_lbrr(packet, (opus_int32)size);
        default: return OPUS_BAD_ARG;
    }
}

int xl_opus_decode(void *handle, const char *data, size_t size, int samples, int fec) {
    Codec *c = handle;
    if (!c || !c->decoder) return OPUS_INVALID_STATE;
    c->size = 0;
    if (size) {
        int duration = xl_opus_info(data, size, c->rate, 0);
        if (duration < 0) return duration;
        if (!fec) samples = duration;
    } else if (fec || samples == 0) {
        return OPUS_INVALID_PACKET;
    }
    if (samples < 1 || samples > c->rate * 120 / 1000 || samples % (c->rate / 400))
        return OPUS_BAD_ARG;
    // Only an explicit loss-concealment call is allowed to pass a null packet.
    const unsigned char *packet = size ? (const unsigned char *)data : NULL;
    int n = opus_decode(c->decoder, packet, (opus_int32)size, c->output.pcm, samples, fec);
    if (n < 0) return n;
    c->size = (size_t)n * c->channels * sizeof(opus_int16);
    return OPUS_OK;
}

xbytesview xl_opus_data(void *handle) {
    Codec *c = handle;
    xbytesview result = {NULL, 0};
    if (c && c->size) {
        result.Data = (const unsigned char *)&c->output;
        result.Size = c->size;
    }
    return result;
}
