// dethrace-wide: writing JSON into a text that grows, and reading it

#include "mcpjson.h"

#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef __EMSCRIPTEN__

int SbReserve(tSb* sb, size_t extra) {

    if (sb->len + extra + 1 > sb->cap) {
        size_t cap = sb->cap ? sb->cap : 1024;
        while (cap < sb->len + extra + 1) {
            cap *= 2;
        }
        char* data = (char*)realloc(sb->data, cap);
        if (data == NULL) {
            return 0;
        }
        sb->data = data;
        sb->cap = cap;
    }
    return 1;
}

void SbAppend(tSb* sb, const char* s) {
    size_t n = strlen(s);

    if (!SbReserve(sb, n)) {
        return;
    }
    memcpy(sb->data + sb->len, s, n + 1);
    sb->len += n;
}

void SbPrintf(tSb* sb, const char* fmt, ...) {
    char tmp[1024];
    va_list ap;

    va_start(ap, fmt);
    vsnprintf(tmp, sizeof(tmp), fmt, ap);
    va_end(ap);
    SbAppend(sb, tmp);
}

/* a JSON string literal, quotes included */
void SbJsonString(tSb* sb, const char* s) {

    SbAppend(sb, "\"");
    for (; *s; s++) {
        unsigned char c = (unsigned char)*s;
        char tmp[8];

        switch (c) {
        case '"':
            SbAppend(sb, "\\\"");
            break;
        case '\\':
            SbAppend(sb, "\\\\");
            break;
        case '\n':
            SbAppend(sb, "\\n");
            break;
        case '\r':
            SbAppend(sb, "\\r");
            break;
        case '\t':
            SbAppend(sb, "\\t");
            break;
        default:
            if (c < 0x20) {
                snprintf(tmp, sizeof(tmp), "\\u%04x", c);
                SbAppend(sb, tmp);
            } else {
                tmp[0] = (char)c;
                tmp[1] = 0;
                SbAppend(sb, tmp);
            }
        }
    }
    SbAppend(sb, "\"");
}

void SbNumber(tSb* sb, double v) {
    char tmp[64];

    snprintf(tmp, sizeof(tmp), "%.10g", v);
    SbAppend(sb, tmp);
}

void SbBase64(tSb* sb, const unsigned char* d, size_t n) {
    static const char tab[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    size_t i;

    if (!SbReserve(sb, n / 3 * 4 + 8)) {
        return;
    }
    for (i = 0; i < n; i += 3) {
        unsigned v = (unsigned)d[i] << 16;
        char q[4];

        if (i + 1 < n) {
            v |= (unsigned)d[i + 1] << 8;
        }
        if (i + 2 < n) {
            v |= d[i + 2];
        }
        q[0] = tab[(v >> 18) & 63];
        q[1] = tab[(v >> 12) & 63];
        q[2] = i + 1 < n ? tab[(v >> 6) & 63] : '=';
        q[3] = i + 2 < n ? tab[v & 63] : '=';
        memcpy(sb->data + sb->len, q, 4);
        sb->len += 4;
    }
    sb->data[sb->len] = 0;
}

static int JNew(tJson* j, int type) {

    if (j->count >= J_MAX_NODES) {
        j->error = 1;
        return -1;
    }
    memset(&j->nodes[j->count], 0, sizeof(tJNode));
    j->nodes[j->count].type = type;
    j->nodes[j->count].child = -1;
    j->nodes[j->count].next = -1;
    return j->count++;
}

static void JSkip(tJson* j) {

    while (*j->p == ' ' || *j->p == '\t' || *j->p == '\r' || *j->p == '\n') {
        j->p++;
    }
}

static char* JString(tJson* j) {
    char* out;
    char* start;

    /* j->p is on the opening quote */
    j->p++;
    start = j->p;
    out = j->p;
    while (*j->p && *j->p != '"') {
        if (*j->p == '\\') {
            j->p++;
            switch (*j->p) {
            case 'n':
                *out++ = '\n';
                break;
            case 't':
                *out++ = '\t';
                break;
            case 'r':
                *out++ = '\r';
                break;
            case 'b':
                *out++ = '\b';
                break;
            case 'f':
                *out++ = '\f';
                break;
            case 'u': {
                unsigned code = 0;
                int i;
                for (i = 0; i < 4 && isxdigit((unsigned char)j->p[1]); i++) {
                    j->p++;
                    code = code * 16 + (unsigned)(isdigit((unsigned char)*j->p) ? *j->p - '0' : (tolower((unsigned char)*j->p) - 'a' + 10));
                }
                *out++ = code < 0x80 ? (char)code : '?';
                break;
            }
            case 0:
                j->error = 1;
                return start;
            default:
                *out++ = *j->p;
            }
            j->p++;
        } else {
            *out++ = *j->p++;
        }
    }
    if (*j->p != '"') {
        j->error = 1;
        return start;
    }
    j->p++;
    *out = 0;
    return start;
}

int JValue(tJson* j, int depth) {
    int n;

    if (depth > 16 || j->error) {
        j->error = 1;
        return -1;
    }
    JSkip(j);
    if (*j->p == '{' || *j->p == '[') {
        char close = *j->p == '{' ? '}' : ']';
        int is_obj = *j->p == '{';
        int last = -1;

        n = JNew(j, is_obj ? J_OBJ : J_ARR);
        j->p++;
        JSkip(j);
        if (*j->p == close) {
            j->p++;
            return n;
        }
        for (;;) {
            char* key = NULL;
            int child;

            JSkip(j);
            if (is_obj) {
                if (*j->p != '"') {
                    j->error = 1;
                    return -1;
                }
                key = JString(j);
                JSkip(j);
                if (*j->p != ':') {
                    j->error = 1;
                    return -1;
                }
                j->p++;
            }
            child = JValue(j, depth + 1);
            if (child < 0 || j->error) {
                j->error = 1;
                return -1;
            }
            j->nodes[child].key = key;
            if (last < 0) {
                j->nodes[n].child = child;
            } else {
                j->nodes[last].next = child;
            }
            last = child;
            JSkip(j);
            if (*j->p == ',') {
                j->p++;
                continue;
            }
            if (*j->p == close) {
                j->p++;
                return n;
            }
            j->error = 1;
            return -1;
        }
    }
    if (*j->p == '"') {
        n = JNew(j, J_STR);
        if (n >= 0) {
            j->nodes[n].str = JString(j);
        }
        return n;
    }
    if (strncmp(j->p, "true", 4) == 0 || strncmp(j->p, "false", 5) == 0) {
        n = JNew(j, J_BOOL);
        if (n >= 0) {
            j->nodes[n].num = *j->p == 't' ? 1 : 0;
        }
        j->p += *j->p == 't' ? 4 : 5;
        return n;
    }
    if (strncmp(j->p, "null", 4) == 0) {
        j->p += 4;
        return JNew(j, J_NULL);
    }
    if (*j->p == '-' || isdigit((unsigned char)*j->p)) {
        char* end;
        double v = strtod(j->p, &end);

        if (end == j->p) {
            j->error = 1;
            return -1;
        }
        n = JNew(j, J_NUM);
        if (n >= 0) {
            j->nodes[n].num = v;
        }
        j->p = end;
        return n;
    }
    j->error = 1;
    return -1;
}

int JGet(tJson* j, int obj, const char* key) {
    int c;

    if (obj < 0 || j->nodes[obj].type != J_OBJ) {
        return -1;
    }
    for (c = j->nodes[obj].child; c >= 0; c = j->nodes[c].next) {
        if (j->nodes[c].key != NULL && strcmp(j->nodes[c].key, key) == 0) {
            return c;
        }
    }
    return -1;
}

double JNumberOr(tJson* j, int obj, const char* key, double def) {
    int n = JGet(j, obj, key);

    return n >= 0 && j->nodes[n].type == J_NUM ? j->nodes[n].num : def;
}

#endif
