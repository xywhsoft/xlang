/* Run in a scratch directory. Extra arguments are real package sources. */
#include "src/parser/xl6_parser_api.h"
#include <stdio.h>
#include <string.h>

#define CHECK(expr) do { if (!(expr)) { \
    fprintf(stderr, "line %d: %s\n", __LINE__, #expr); return 1; \
} } while (0)

static int sameRange(XL6_AstRange a, XL6_AstRange b)
{
    return a.known == b.known && a.startOffset == b.startOffset && a.endOffset == b.endOffset &&
        a.startLine == b.startLine && a.startColumn == b.startColumn &&
        a.endLine == b.endLine && a.endColumn == b.endColumn;
}

static int independentString(const char* a, const char* b)
{
    return (!a && !b) || (a && b && a != b && !strcmp(a, b));
}

static int independentTree(const XL6_AstNode* a, const XL6_AstNode* b)
{
    CHECK(a && b && a != b && a->kind == b->kind && a->flags == b->flags);
    CHECK(a->source && b->source && a->source != b->source);
    CHECK(!strcmp(xl6AstSourcePath(a), xl6AstSourcePath(b)));
    CHECK(!strcmp(a->source->importNamespace, "first") && !b->source->importNamespace);
    CHECK(a->line == b->line && a->column == b->column);
    CHECK(sameRange(a->range, b->range) && sameRange(a->tokenRange, b->tokenRange));
    CHECK(independentString(a->text, b->text) && independentString(a->doc, b->doc));
    CHECK(a->literalDecoded == b->literalDecoded && a->literalScalar == b->literalScalar);
    CHECK(a->literalSize == b->literalSize);
    if (a->literalDecoded) {
        CHECK(a->literalData && b->literalData && a->literalData != b->literalData);
        CHECK(!memcmp(a->literalData, b->literalData, a->literalSize + 1));
    }
    CHECK(a->childCount == b->childCount);
    for (size_t i = 0; i < a->childCount; ++i)
        CHECK(!independentTree(a->children[i], b->children[i]));
    return 0;
}

static int repeatFile(const char* path, XL6_ParseCache* cache)
{
    XL6_ParseResult a, b;
    xl6ParseResultInit(&a);
    xl6ParseResultInit(&b);
    CHECK(xl6ParseFileCached(path, &a, cache));
    size_t saved = cache->bytes;
    CHECK(xl6AstBindSourceNamespace(a.root, "first"));
    CHECK(xl6ParseFileCached(path, &b, cache));
    CHECK(saved == cache->bytes && saved <= 16u * 1024u * 1024u);
    CHECK(!independentTree(a.root, b.root));
    xl6ParseResultFree(&a);
    CHECK(xl6AstBindSourceNamespace(b.root, "second"));
    xl6ParseResultFree(&b);
    return 0;
}

static int writeFixture(const char* path, const char* code)
{
    FILE* f = fopen(path, "wb");
    CHECK(f);
    for (int i = 0; i < 256; ++i) CHECK(fputs("// test padding\n", f) >= 0);
    CHECK(fputs(code, f) >= 0 && !fclose(f));
    return 0;
}

static int checkDeferred(const char* path, const char* code, int eligible)
{
    XL6_ParseCache cache = {0};
    XL6_ParseResult first, hit;
    const struct XL6_ParsedFile* file = NULL;
    xl6ParseResultInit(&first);
    xl6ParseResultInit(&hit);
    CHECK(!writeFixture(path, code));
    CHECK(xl6ParseImportFile(path, &first, &cache, &file) && !file);
    CHECK(xl6AstBindSourceNamespace(first.root, "first"));
    CHECK(xl6ParseImportFile(path, &hit, &cache, &file));
    CHECK((file != NULL) == eligible);
    if (eligible) {
        CHECK(hit.root->childCount == 2 && !hit.root->children[0]->childCount);
        CHECK(hit.root->children[1]->childCount == 1);
        CHECK(!strcmp(hit.root->children[1]->children[0]->text, "nativeAbs"));
        /* Materialization must use the verified bytes even if disk has changed. */
        CHECK(!writeFixture(path, "func changed(\n"));
        XL6_AstNode* full = xl6ParseRestoreFile(file);
        xl6ParseCacheFree(&cache);
        CHECK(!independentTree(first.root, full));
        xl6AstFree(full);
    } else {
        CHECK(!independentTree(first.root, hit.root));
    }
    xl6ParseResultFree(&first);
    xl6ParseResultFree(&hit);
    xl6ParseCacheFree(&cache);
    return 0;
}

int main(int argc, char** argv)
{
    const char* path = "cache-input.xl";
    XL6_ParseCache cache = {0};
    XL6_ParseResult r;
    CHECK(!writeFixture(path, "/// test\nfunc a()\n print(\"a\\0b\", \"\", 'A')\nend\n"));
    CHECK(!repeatFile(path, &cache));
    CHECK(cache.bytes && cache.files);
    size_t saved = cache.bytes;
    /* A same-length edit in the same timestamp tick must invalidate a hit. */
    CHECK(!writeFixture(path, "/// test\nfunc b()\n print(\"a\\0b\", \"\", 'A')\nend\n"));
    xl6ParseResultInit(&r);
    CHECK(xl6ParseFileCached(path, &r, &cache) && cache.bytes > saved);
    xl6ParseCacheFree(&cache);
    CHECK(!cache.bytes && !cache.files);
    CHECK(r.root->childCount && r.root->children[0]->kind == XL6_AST_FUNC);
    CHECK(!strcmp(r.root->children[0]->children[0]->text, "b"));
    xl6ParseResultFree(&r);
    CHECK(!writeFixture(path, "func broken(\n"));
    xl6ParseResultInit(&r);
    CHECK(!xl6ParseFileCached(path, &r, &cache) && r.diags.count && !cache.bytes);
    xl6ParseResultFree(&r);
    CHECK(!checkDeferred(path, "export typedef Count = int\n"
                        "export extern \"abs\" func nativeAbs(c_int value) as c_int\n", 1));
    CHECK(!checkDeferred(path, "class Box\n module_types.Point value\nend\n", 0));
    CHECK(!checkDeferred(path, "class Box\n int value = helper.value\nend\n", 0));
    CHECK(!checkDeferred(path, "import helper\nexport typedef Count = int\n", 0));
    CHECK(!checkDeferred(path, "println(\"init\")\nexport typedef Count = int\n", 0));
    for (int i = 1; i < argc; ++i) CHECK(!repeatFile(argv[i], &cache));
    printf("package files=%d, cache bytes=%zu\n", argc - 1, cache.bytes);
    xl6ParseCacheFree(&cache);
    return 0;
}
