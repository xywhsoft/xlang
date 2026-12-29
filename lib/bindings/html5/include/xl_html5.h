#pragma once

typedef struct xl_html5_doc xl_html5_doc;
typedef struct xl_html5_node xl_html5_node;

int xl_html5_open(const char *html, xl_html5_doc **out);
void xl_html5_close(xl_html5_doc *doc);
int xl_html5_select(xl_html5_doc *doc, xl_html5_node *root, const char *css, int limit);
xl_html5_node *xl_html5_at(xl_html5_doc *doc, int index);
xl_html5_node *xl_html5_relative(xl_html5_node *node, int direction);
int xl_html5_read(xl_html5_doc *doc, xl_html5_node *node, int op, const char *name);
const char *xl_html5_result(xl_html5_doc *doc);
int xl_html5_attr(xl_html5_node *node, const char *name, const char *value, int remove);
int xl_html5_text(xl_html5_node *node, const char *value, int replace);
int xl_html5_add(xl_html5_node *node, const char *tag, xl_html5_node **out);
int xl_html5_move(xl_html5_node *target, xl_html5_node *node);
int xl_html5_fragment(xl_html5_node *node, const char *value, int position);
int xl_html5_duplicate(xl_html5_node *target, xl_html5_node *source, int deep, xl_html5_node **out);
