#include "yaml_binding.h"
#include "../include/yaml_tree_abi.h"

#include <limits.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    char *text;
    size_t length;
    size_t capacity;
    bool failed;
} PathMessages;

typedef struct XlYamlParser {
    struct fy_path_parser *parser;
    struct fy_diag *diag;
    unsigned flags;
    PathMessages messages;
} XlYamlParser;

typedef struct XlYamlExpression {
    struct fy_path_expr *value;
    char *error;
    /* Parsed tokens may still point into this input after the parser is reset. */
    char source[];
} XlYamlExpression;

typedef struct XlYamlExecutor {
    struct fy_path_exec *exec;
    struct fy_diag *diag;
    PathMessages messages;
    void *cursor;
} XlYamlExecutor;

static void collect_message(struct fy_diag *diag, void *context, const char *text, size_t length)
{
    (void)diag;
    PathMessages *messages = context;
    if (!length || messages->failed) return;
    if (length > SIZE_MAX - messages->length - 1) {
        messages->failed = true;
        return;
    }
    size_t required = messages->length + length + 1;
    if (required > messages->capacity) {
        size_t capacity = required <= SIZE_MAX / 2 ? required * 2 : required;
        char *copy = malloc(capacity);
        if (!copy) {
            messages->failed = true;
            return;
        }
        if (messages->length) memcpy(copy, messages->text, messages->length);
        free(messages->text);
        messages->text = copy;
        messages->capacity = capacity;
    }
    memcpy(messages->text + messages->length, text, length);
    messages->length += length;
    messages->text[messages->length] = '\0';
}

static struct fy_diag *path_diag(PathMessages *messages, enum fy_error_type level)
{
    struct fy_diag_cfg config;
    fy_diag_cfg_default(&config);
    config.fp = NULL;
    config.colorize = false;
    config.output_fn = collect_message;
    config.user = messages;
    config.level = level;
    return fy_diag_create(&config);
}

XL_YAML_API void xl_yaml_path_parser_close(XlYamlParser *parser)
{
    if (!parser) return;
    fy_path_parser_destroy(parser->parser);
    fy_diag_destroy(parser->diag);
    free(parser->messages.text);
    free(parser);
}

XL_YAML_API XlYamlParser *xl_yaml_path_parser(unsigned flags)
{
    XlYamlParser *parser = calloc(1, sizeof(*parser));
    if (!parser) return NULL;
    parser->flags = flags;
    parser->diag = path_diag(&parser->messages, FYET_ERROR);
    if (!parser->diag) goto fail;
    struct fy_path_parse_cfg config = {.flags = flags, .diag = parser->diag};
    parser->parser = fy_path_parser_create(&config);
    if (!parser->parser) goto fail;
    return parser;
fail:
    xl_yaml_path_parser_close(parser);
    return NULL;
}

XL_YAML_API int xl_yaml_path_parser_reset(XlYamlParser *parser)
{
    if (!parser) return -1;
    int rc = parser->parser ? fy_path_parser_reset(parser->parser) : 0;
    fy_diag_reset_error(parser->diag);
    free(parser->messages.text);
    parser->messages = (PathMessages){0};
    return rc;
}

XL_YAML_API void xl_yaml_expression_close(XlYamlExpression *expression)
{
    if (!expression) return;
    fy_path_expr_free(expression->value);
    free(expression->error);
    free(expression);
}

XL_YAML_API XlYamlExpression *xl_yaml_path_compile(XlYamlParser *parser, const char *source,
                                                   size_t length, unsigned flags)
{
    if (!source || !length || length > INT_MAX || memchr(source, 0, length)) return NULL;
    XlYamlExpression *expression = calloc(1, sizeof(*expression) + length + 1);
    if (!expression) return NULL;
    memcpy(expression->source, source, length);
    PathMessages messages = {0};
    if (parser) {
        if (!parser->parser) {
            struct fy_path_parse_cfg config = {.flags = parser->flags, .diag = parser->diag};
            parser->parser = fy_path_parser_create(&config);
            if (!parser->parser) {
                xl_yaml_expression_close(expression);
                return NULL;
            }
        }
        expression->value = fy_path_parse_expr_from_string(parser->parser, expression->source, length);
        messages = parser->messages;
        parser->messages = (PathMessages){0};
        /* Release queued tokens while the possibly rejected input is still live. */
        xl_yaml_path_parser_reset(parser);
        /* 0.9.6 reset does not restore expr_mode after e.g. an unmatched '('.
           Recreate only the failed parser before the next compilation. */
        if (!expression->value) {
            fy_path_parser_destroy(parser->parser);
            parser->parser = NULL;
        }
    } else {
        struct fy_diag *diag = path_diag(&messages, FYET_ERROR);
        if (!diag) {
            xl_yaml_expression_close(expression);
            return NULL;
        }
        struct fy_path_parse_cfg config = {.flags = flags, .diag = diag};
        expression->value = fy_path_expr_build_from_string(&config, expression->source, length);
        fy_diag_destroy(diag);
    }
    if (messages.failed) {
        free(messages.text);
        xl_yaml_expression_close(expression);
        return NULL;
    }
    if (!expression->value) expression->error = messages.text;
    else free(messages.text);
    return expression;
}

XL_YAML_API struct fy_path_expr *xl_yaml_expression_value(XlYamlExpression *expression)
{
    return expression ? expression->value : NULL;
}

XL_YAML_API const char *xl_yaml_expression_error(XlYamlExpression *expression)
{
    if (expression && expression->value) return NULL;
    return expression && expression->error ? expression->error : "Invalid YPath expression";
}

XL_YAML_API void *xl_yaml_expression_dump(XlYamlExpression *expression, int severity, const char *banner)
{
    if (!expression || !expression->value || severity < FYET_DEBUG || severity >= FYET_MAX) return NULL;
    PathMessages messages = {0};
    struct fy_diag *diag = path_diag(&messages, severity);
    if (!diag) return NULL;
    fy_path_expr_dump(expression->value, diag, severity, 0, banner && *banner ? banner : NULL);
    fy_diag_destroy(diag);
    if (messages.failed) {
        free(messages.text);
        return NULL;
    }
    return messages.text;
}

XL_YAML_API void xl_yaml_path_executor_close(XlYamlExecutor *executor)
{
    if (!executor) return;
    fy_path_exec_destroy(executor->exec);
    fy_diag_destroy(executor->diag);
    free(executor->messages.text);
    free(executor);
}

XL_YAML_API XlYamlExecutor *xl_yaml_path_executor(unsigned flags)
{
    XlYamlExecutor *executor = calloc(1, sizeof(*executor));
    if (!executor) return NULL;
    executor->diag = path_diag(&executor->messages, FYET_ERROR);
    if (!executor->diag) goto fail;
    struct fy_path_exec_cfg config = {.flags = flags, .diag = executor->diag};
    executor->exec = fy_path_exec_create(&config);
    if (!executor->exec) goto fail;
    return executor;
fail:
    xl_yaml_path_executor_close(executor);
    return NULL;
}

XL_YAML_API int xl_yaml_path_executor_reset(XlYamlExecutor *executor)
{
    if (!executor) return -1;
    executor->cursor = NULL;
    int status = fy_path_exec_reset(executor->exec);
    fy_diag_reset_error(executor->diag);
    free(executor->messages.text);
    executor->messages = (PathMessages){0};
    return status;
}

XL_YAML_API int xl_yaml_path_execute(XlYamlExecutor *executor, XlYamlExpression *expression, struct fy_node *node)
{
    if (!executor || !expression || !expression->value || !node) return -1;
    executor->cursor = NULL;
    int rc = fy_path_exec_execute(executor->exec, expression->value, node);
    return executor->messages.failed ? -1 : rc;
}

XL_YAML_API const char *xl_yaml_path_error(XlYamlExecutor *executor)
{
    if (executor && executor->messages.failed) return "Unable to allocate YPath diagnostics";
    return executor && executor->messages.text ? executor->messages.text : "YPath execution failed";
}

XL_YAML_API struct fy_node *xl_yaml_path_next(XlYamlExecutor *executor)
{
    return fy_path_exec_results_iterate(executor->exec, &executor->cursor);
}
