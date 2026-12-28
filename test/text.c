#include "harness/text.h"
#include "test.h"

#include <string.h>

// Text never leaves its place: what is behind it stays, however long the text is

void Test_Text(void) {
    char room[12];

    memset(room, '#', sizeof(room));
    Text_Copy(room, 8, "short");
    CHECK(strcmp(room, "short") == 0);
    Text_Copy(room, 8, "exactly"); // 7 and the zero
    CHECK(strcmp(room, "exactly") == 0);
    Text_Copy(room, 8, "much too long");
    CHECK(strcmp(room, "much to") == 0);
    CHECK(room[8] == '#');
    Text_Add(room, 8, "more"); // full
    CHECK(strcmp(room, "much to") == 0);
    Text_Copy(room, 8, "ab");
    Text_Add(room, 8, "cdefghij");
    CHECK(strcmp(room, "abcdefg") == 0);
    CHECK(room[8] == '#');
    Text_Copy(room, 8, room + 2); // in one place
    CHECK(strcmp(room, "cdefg") == 0);
    Text_Copy(room, 0, "x");
    CHECK(room[0] == 'c');
    memset(room, '#', sizeof(room)); // no zero in the place: nothing is added, nothing is written behind it
    Text_Add(room, 8, "x");
    CHECK(room[7] == '#' && room[8] == '#');
    Text_Copy(room, 1, "x");
    CHECK(room[0] == '\0' && room[1] == '#');
}
