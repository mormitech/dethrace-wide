#ifndef MCPJSON_H
#define MCPJSON_H

/* dethrace-wide, for the MCP server only: a growing string for building replies, and a small JSON reader. */

#include <stddef.h>

typedef struct {
    char* data;
    size_t len;
    size_t cap;
} tSb;

int SbReserve(tSb* sb, size_t extra); // 0: there is no memory for it, the text stays as it was
void SbAppend(tSb* sb, const char* s);
void SbPrintf(tSb* sb, const char* fmt, ...);
void SbJsonString(tSb* sb, const char* s); /* with the quotes */
void SbNumber(tSb* sb, double v);
void SbBase64(tSb* sb, const unsigned char* d, size_t n);

/* The reader works in place, on a copy of the request: set p and call JValue(j, 0), which gives the number of the outermost node, or -1 */
enum { J_NULL,
    J_BOOL,
    J_NUM,
    J_STR,
    J_ARR,
    J_OBJ };

typedef struct {
    int type;
    double num;
    char* str;
    char* key;
    int child;
    int next;
} tJNode;

#define J_MAX_NODES 1024

typedef struct {
    tJNode nodes[J_MAX_NODES];
    int count;
    char* p;
    int error;
} tJson;

/* Reads one value and all in it from j->p. Its node, -1 = it is no JSON */
int JValue(tJson* j, int depth);
int JGet(tJson* j, int obj, const char* key);                     /* the node with that key, -1 if there is none */
double JNumberOr(tJson* j, int obj, const char* key, double def); /* def: there is none, or it is not a number */

#endif
