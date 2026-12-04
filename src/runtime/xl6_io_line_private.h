#ifndef XL6_IO_LINE_PRIVATE_H
#define XL6_IO_LINE_PRIVATE_H
#include "xl6_io_private.inc"

typedef struct xlir_io_lines {
    xlinereader* stream;
    xlineview view;
    bool hasLine;
    unsigned origin;
    xrtownershipref contextOwner;
} xlir_io_lines;

#endif
