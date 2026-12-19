#pragma once

#include <__xl_runtime/xrt_decl.h>

typedef struct {
    xrtownershipref reference;
    bool (*Hold)(const void *);
    bool (*Drop)(const void *);
} XlYamlOwner;

typedef int (*XlYamlInput)(void *buffer, int capacity, void *context);
typedef int (*XlYamlOutput)(int kind, const char *text, size_t length, void *context);

int xl_yaml_input_copy(void *buffer, int capacity, const void *data, size_t length);
void *xl_yaml_reader_input(unsigned flags, XlYamlInput input, void *context, const XlYamlOwner *owner);
struct fy_document_iterator;
int xl_yaml_walk_write(struct fy_document_iterator *walk, unsigned flags, unsigned extra, XlYamlOutput output, void *context);
int xl_yaml_reader_write(void *reader, unsigned flags, unsigned extra, XlYamlOutput output, void *context);
void *xl_yaml_writer_output(unsigned flags, unsigned extra, XlYamlOutput output, void *context, const XlYamlOwner *owner);
int xl_yaml_writer_end_output(void *emitter);
int xl_yaml_reader_reset_input(void *reader, XlYamlInput input, void *context, const XlYamlOwner *owner);
int xl_yaml_reader_busy(void *reader);
int xl_yaml_writer_busy(void *emitter);
