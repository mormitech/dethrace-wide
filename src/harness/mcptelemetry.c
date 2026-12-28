/* dethrace-wide: the telemetry_get tool of the MCP server, which reads the drives that the player saved */

#include "mcptools.h"

#include "harness/capture.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef __EMSCRIPTEN__

#define TELEMETRY_LINE 32768
#define TELEMETRY_COLUMNS 1024

/* Is this column (name or name.number) in the wanted list? */
static int WantedColumn(const char* list, const char* column) {
    size_t whole = strlen(column);
    size_t base = strcspn(column, ".");

    while (*list != 0) {
        size_t n;

        list += strspn(list, ", ");
        n = strcspn(list, ", ");
        if (n > 0 && (n == whole || n == base) && strncmp(list, column, n) == 0) {
            return 1;
        }
        list += n;
    }
    return 0;
}

int Mcp_Telemetry(tSb* text, tJson* j, int args) {
    static char line[TELEMETRY_LINE];
    static unsigned char wanted[TELEMETRY_COLUMNS];
    static tCapture_file files[200];
    int count = Capture_ListFiles(files, 200);
    int list = JGet(j, args, "list");
    int name = JGet(j, args, "name");
    int cols = JGet(j, args, "columns");
    const char* file = name >= 0 && j->nodes[name].type == J_STR ? j->nodes[name].str : NULL;
    const char* columns = cols >= 0 && j->nodes[cols].type == J_STR && j->nodes[cols].str[0] != 0 ? j->nodes[cols].str : NULL;
    double from = JNumberOr(j, args, "from_ms", -1e18);
    double to = JNumberOr(j, args, "to_ms", 1e18);
    int every = (int)JNumberOr(j, args, "every", 1);
    int offset = (int)JNumberOr(j, args, "offset", 0);
    int limit = (int)JNumberOr(j, args, "limit", 500);
    char path[600];
    FILE* f;
    int known = 0;
    int have_columns = 0;
    int time_column = -1;
    int found = 0;
    int rows = 0; /* in the part asked for */
    int left = 0; /* after "every" */
    int shown = 0;
    double first_ms = 0;
    double last_ms = 0;
    int i;

    if (list >= 0 && j->nodes[list].type == J_BOOL && j->nodes[list].num != 0.0) {
        int n = 0;

        SbAppend(text, "[");
        for (i = 0; i < count; i++) {
            if (strstr(files[i].name, ".csv") != NULL) {
                SbPrintf(text, "%s{\"name\":\"%s\",\"size\":%ld,\"age_s\":%ld}", n++ ? "," : "", files[i].name, files[i].size, files[i].age_s);
            }
        }
        SbAppend(text, "]");
        return 1;
    }
    for (i = 0; i < count && file == NULL; i++) {
        if (strstr(files[i].name, ".csv") != NULL) {
            file = files[i].name;
        }
    }
    if (file == NULL) {
        SbAppend(text, "No telemetry has been saved yet: in a race, hold LB and choose Save telemetry.");
        return 0;
    }
    if (strstr(file, ".csv") == NULL || !Capture_FindFile(file, path, sizeof(path)) || (f = fopen(path, "r")) == NULL) {
        SbAppend(text, "No such telemetry file. list=true shows them.");
        return 0;
    }
    every = every < 1 ? 1 : every;
    offset = offset < 0 ? 0 : offset;
    limit = limit < 1 ? 1 : limit > 5000 ? 5000
                                         : limit;
    SbAppend(text, "file ");
    SbAppend(text, file);
    SbAppend(text, "\n");
    while (fgets(line, sizeof(line), f) != NULL) {
        char* s = line;
        int column;

        line[strcspn(line, "\r\n")] = 0;
        if (line[0] == '#') {
            known |= strncmp(line, "# dethrace-drive", 16) == 0;
            if (columns == NULL && known) {
                SbAppend(text, line);
                SbAppend(text, "\n");
            }
            continue;
        }
        if (!known) {
            break;
        }
        if (!have_columns) {
            have_columns = 1;
            if (columns == NULL) {
                SbAppend(text, "columns: ");
                SbAppend(text, line);
                SbAppend(text, "\n");
            }
            for (column = 0; s != NULL && column < TELEMETRY_COLUMNS; column++) {
                char* next = strchr(s, ',');

                if (next != NULL) {
                    *next++ = 0;
                }
                if (strcmp(s, "game_ms") == 0) {
                    time_column = column;
                }
                wanted[column] = (unsigned char)(columns != NULL && WantedColumn(columns, s));
                if (wanted[column]) {
                    SbAppend(text, found++ ? "," : "");
                    SbAppend(text, s);
                }
                s = next;
            }
            for (; column < TELEMETRY_COLUMNS; column++) {
                wanted[column] = 0;
            }
            if (columns != NULL) {
                if (found == 0) {
                    break;
                }
                SbAppend(text, "\n");
            }
            continue;
        }
        /* the race time decides whether the row is wanted */
        for (column = 0; column < time_column && s != NULL; column++) {
            s = strchr(s, ',');
            s = s != NULL ? s + 1 : NULL;
        }
        if (s == NULL || time_column < 0) {
            continue;
        }
        {
            double t = atof(s);

            if (t < from || t > to) {
                continue;
            }
            if (rows == 0) {
                first_ms = t;
            }
            last_ms = t;
        }
        if (rows++ % every != 0) {
            continue;
        }
        left++;
        if (columns != NULL && left > offset && shown < limit) {
            int n = 0;

            s = line;
            for (column = 0; s != NULL && column < TELEMETRY_COLUMNS; column++) {
                char* next = strchr(s, ',');

                if (next != NULL) {
                    *next++ = 0;
                }
                if (wanted[column]) {
                    SbAppend(text, n++ ? "," : "");
                    SbAppend(text, s);
                }
                s = next;
            }
            SbAppend(text, "\n");
            shown++;
        }
    }
    fclose(f);
    if (!known) {
        SbAppend(text, "This file is not telemetry of the game.");
        return 0;
    }
    if (columns != NULL && found == 0) {
        SbAppend(text, "None of these columns is in the file. Call without columns for their names.");
        return 0;
    }
    SbPrintf(text, "rows %d, game_ms %.0f to %.0f", rows, first_ms, last_ms);
    if (columns != NULL) {
        SbPrintf(text, ", shown %d", shown);
        if (offset + shown < left) {
            SbPrintf(text, " (more: next offset %d)", offset + shown);
        }
    }
    SbAppend(text, "\n");
    return 1;
}

#endif
