#pragma once
#include <__xl_runtime/xrt_decl.h>

void *xl_opus_encoder(int rate, int channels, int application);
void *xl_opus_decoder(int rate, int channels);
void xl_opus_close(void *codec);
int xl_opus_reset(void *codec);
int xl_opus_set(void *codec, int option, int value);
long long xl_opus_get(void *codec, int option);
int xl_opus_encode(void *codec, const char *pcm, size_t size);
int xl_opus_decode(void *codec, const char *packet, size_t size, int samples, int fec);
xbytesview xl_opus_data(void *codec);
int xl_opus_info(const char *packet, size_t size, int rate, int field);

void *xl_opus_rp_create(void);
void xl_opus_rp_close(void *handle);
int xl_opus_rp_reset(void *handle);
int xl_opus_rp_add(void *handle, const char *packet, size_t size);
int xl_opus_rp_frames(void *handle);
int xl_opus_rp_emit(void *handle, int first, int count, int padded_size);
xbytesview xl_opus_rp_data(void *handle);
