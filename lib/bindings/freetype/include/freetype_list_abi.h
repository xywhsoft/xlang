#pragma once
#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_LIST_H

typedef FT_Error (*xl_ft_visit)(void *node, void *user);
typedef void (*xl_ft_dispose)(void *data, void *user);
void *xl_ft_list_new(void);
void xl_ft_list_delete(void *list);
void *xl_ft_node_new(void *data);
void xl_ft_node_retain(void *node);
void xl_ft_node_release(void *node);
void *xl_ft_node_data(void *node);
void *xl_ft_node_neighbor(void *node, int forward);
int xl_ft_node_linked(void *node);
void *xl_ft_list_end(void *list, int tail);
void *xl_ft_list_find(void *list, void *data);
int xl_ft_list_add(void *list, void *node, int front);
int xl_ft_list_remove(void *list, void *node);
int xl_ft_list_up(void *list, void *node);
FT_Error xl_ft_list_iterate(void *list, xl_ft_visit visit, void *user);
void xl_ft_list_clear(void *list, xl_ft_dispose dispose, void *user);
