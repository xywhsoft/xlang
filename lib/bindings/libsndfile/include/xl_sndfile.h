#pragma once
#include <__xl_runtime/xrt_decl.h>

int xl_snd_format(const char *container, const char *encoding, int rate, int channels);
void *xl_snd_open(const char *path, int writing, int format, int rate, int channels);
void *xl_snd_input(const char *data, size_t size, int format, int rate, int channels);
void *xl_snd_output(int format, int rate, int channels, int limit);
int xl_snd_finish(void *handle);
xbytesview xl_snd_bytes(void *handle);
int xl_snd_close(void *handle);
long long xl_snd_value(void *handle, int key);
xstrview xl_snd_text(void *handle, int field);
int xl_snd_tag(void *handle, int key, const char *value);
long long xl_snd_seek(void *handle, long long offset, int whence);
int xl_snd_read(void *handle, int frames, int pcm);
xbytesview xl_snd_pcm(void *handle);
double xl_snd_sample(void *handle, int index);
int xl_snd_write_pcm(void *handle, const char *data, size_t size);
int xl_snd_write_samples(void *handle, const double *samples, int count);
