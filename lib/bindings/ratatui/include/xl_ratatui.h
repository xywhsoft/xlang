#pragma once

#ifdef __cplusplus
extern "C" {
#endif

typedef struct xl_tui_frame xl_tui_frame;
typedef struct xl_tui_terminal xl_tui_terminal;
xl_tui_frame *xl_tui_new(int width, int height);
void xl_tui_free(xl_tui_frame *frame);
void xl_tui_clear(xl_tui_frame *frame);
int xl_tui_draw(xl_tui_frame *frame, int widget, int x, int y, int width, int height,
                const char *text, int option, int color, int modifier);
const char *xl_tui_row(xl_tui_frame *frame, int index);
xl_tui_terminal *xl_tui_open(void);
void xl_tui_close(xl_tui_terminal *term);
int xl_tui_size(xl_tui_terminal *term);
int xl_tui_present(xl_tui_terminal *term, xl_tui_frame *frame);
const char *xl_tui_read(xl_tui_terminal *term, int timeout_ms);

#ifdef __cplusplus
}
#endif
