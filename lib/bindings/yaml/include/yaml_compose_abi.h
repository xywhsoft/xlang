#pragma once

#include <stdbool.h>

/* Private event payload, valid only for the synchronous callback. */
typedef struct XlYamlPath {
    struct fy_path *path;
    const char *text, *component, *parent;
    int depth, index;
    bool root, mapping, sequence, key, value, collection, complex;
} XlYamlPath;

typedef int (*XlYamlVisit)(void *event, void *key, void *tag, const XlYamlPath *path, void *context);
int xl_yaml_compose(void *reader, XlYamlVisit visit, void *context);
/* Controlled callbacks return 0 to stop, 1 to continue, 2 at a collection
 * start to skip its children, or a negative value to abort. */
int xl_yaml_compose_controlled(void *reader, XlYamlVisit visit, void *context);
/* Consume at most budget events. With resolution enabled, loading a whole
 * document precedes replay. 2 resumes, 1 stopped, 0 EOF, negative on error. */
int xl_yaml_compose_batch(void *reader, int budget, XlYamlVisit visit, void *context);
int xl_yaml_path_root(const XlYamlPath *path);
void xl_yaml_path_set_root(const XlYamlPath *path, int data);
int xl_yaml_path_last(const XlYamlPath *path);
void xl_yaml_path_set_last(const XlYamlPath *path, int data);
int xl_yaml_path_parent(const XlYamlPath *path);
void xl_yaml_path_set_parent(const XlYamlPath *path, int data);
int xl_yaml_path_key(const XlYamlPath *path);
void xl_yaml_path_set_key(const XlYamlPath *path, int data);
int xl_yaml_path_owner(const XlYamlPath *path);
void xl_yaml_path_set_owner(const XlYamlPath *path, int data);
