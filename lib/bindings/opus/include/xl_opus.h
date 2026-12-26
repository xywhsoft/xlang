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
