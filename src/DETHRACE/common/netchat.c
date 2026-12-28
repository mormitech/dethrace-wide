// dethrace-wide: messages between the players (netchat.h): the list of phrases, the host's orders, and the lines on the screen

#include "netchat.h"
#include "brender.h"
#include "constants.h"
#include "controls.h"
#include "displays.h"
#include "globvars.h"
#include "globvrbm.h"
#include "globvrkm.h"
#include "globvrpb.h"
#include "grafdata.h"
#include "graphics.h"
#include "harness/devices.h"
#include "harness/hooks.h"
#include "harness/text.h"
#include "input.h"
#include "netgame.h"
#include "network.h"
#include "pd/sys.h"
#include "seat.h"
#include "seatinput.h"
#include "session.h"
#include "split.h"
#include "utility.h"
#ifdef DETHRACE_PLATFORM_LAB
#include "harness/lab.h"
#endif
#include <ctype.h>
#include <stdio.h>
#include <string.h>

#ifdef DETHRACE_FIX_BUGS

#define TEXT_SIZE sizeof(((tNet_message_chat*)0)->text)
#define LINES 4
#define SHOWN_FOR 7000 // ms
#define SURE_FOR 10000 // ms in which the host can choose a player once more to throw them out
#define HOLD 150       // ms: how long RB is held before the list opens
#define STEP 170       // ms from one phrase to the next while the stick is held
#define SAVED_UP 4     // so many messages at once,
#define NEXT_ONE 1500  // then one in this time (ms)
#define AT_ONCE 8      // phrases on the screen

extern char* gAbuse_text[10];
extern char gString[84];
extern int gEntering_message;

typedef struct tAllowance {
    tU32 since; // when the oldest of the messages that still count was paid for
} tAllowance;

typedef struct tLine {
    char name[32];
    char text[TEXT_SIZE];
    int colour;
    tU32 time;
} tLine;

static const char* const gPhrases[] = { "HELP ME!", "FOLLOW ME!", "WELL DONE!", "SORRY!" };

static tLine gLines[LINES]; // the newest one last
static tAllowance gHere[MAX_SEATS];
static struct {
    tPlayer_ID id;
    tAllowance allowance;
} gThere[COUNT_OF(gNet_players)];
static int gNext_there;
static tPlayer_ID gMuted[16];
static int gMuted_count;

SEAT_VAR static int gList_open;
SEAT_VAR static int gList_down;
SEAT_VAR static int gList_choice; // -1 = none
SEAT_VAR static tU32 gList_since;
SEAT_VAR static tU32 gList_stepped;

static tPlayer_ID gSure_id; // whom the host has chosen to throw out; once more, and it is done
static tU32 gSure_since;

static const int gName_fonts[] = { kFont_ORANGHED, kFont_BLUEHEAD, kFont_GREENHED, kFont_NEWRED, kFont_NEWHITE, kFont_GRYLIT };

int Chat_Allowed(void) {

    return gNet_mode != eNet_mode_none && gCurrent_net_game != NULL && gCurrent_net_game->options.enable_text_messages;
}

void Chat_GameBegins(void) {

    memset(gLines, 0, sizeof(gLines));
    memset(gHere, 0, sizeof(gHere));
    memset(gThere, 0, sizeof(gThere));
    gMuted_count = 0;
    gSure_since = 0;
}

// A few at once are fine, a flood is not
static int Pay(tAllowance* pAllowance) {
    tU32 now = PDGetTotalTime();
    tU32 full = SAVED_UP * NEXT_ONE;

    if (pAllowance->since == 0 || now - pAllowance->since > full) {
        pAllowance->since = now - full;
    }
    if (now - pAllowance->since < NEXT_ONE) {
        return 0;
    }
    pAllowance->since += NEXT_ONE;
    return 1;
}

static void Show(int pPlayer, const char* pText) {
    tLine* line = &gLines[LINES - 1];

    memmove(&gLines[0], &gLines[1], (LINES - 1) * sizeof(gLines[0]));
    memset(line, 0, sizeof(*line));
    snprintf(line->name, sizeof(line->name), "%.20s:", gNet_players[pPlayer].player_name);
    snprintf(line->text, sizeof(line->text), "%s", pText);
    line->colour = pPlayer % COUNT_OF(gName_fonts);
    line->time = PDGetTotalTime();
#ifdef DETHRACE_PLATFORM_LAB
    {
        char all[100];

        snprintf(all, sizeof(all), "%s %s", line->name, line->text);
        Lab_Text(all);
    }
#endif
}

static int MutedAt(tPlayer_ID pID) {
    int i;

    for (i = 0; i < gMuted_count; i++) {
        if (gMuted[i] == pID) {
            return i;
        }
    }
    return -1;
}

int Chat_HostPassesOn(tPlayer_ID pSender) {
    int i;

    if (!Chat_Allowed() || MutedAt(pSender) >= 0) {
        return 0;
    }
    for (i = 0; i < COUNT_OF(gThere); i++) {
        if (gThere[i].id == pSender) {
            return Pay(&gThere[i].allowance);
        }
    }
    i = gNext_there;
    gNext_there = (gNext_there + 1) % COUNT_OF(gThere);
    gThere[i].id = pSender;
    gThere[i].allowance.since = 0;
    return Pay(&gThere[i].allowance);
}

void Chat_Received(const tNet_message_chat* pChat) {
    tNet_game_player_info* player = NetPlayerFromID(pChat->player);

    if (player != NULL && pChat->text[0] != '\0' && Chat_Allowed() && Session_SeatOfID(pChat->player) < 0) {
        Show(player - gNet_players, pChat->text);
    }
}

static int SameStart(const char* pText, const char* pStart) {

    while (*pStart != '\0') {
        if (toupper((unsigned char)*pText++) != toupper((unsigned char)*pStart++)) {
            return 0;
        }
    }
    return 1;
}

static void Tell(const char* pWhat, const char* pWho) {
    char s[64];

    snprintf(s, sizeof(s), "%s%.20s", pWhat, pWho);
    Show(gThis_net_player_index, s);
}

static void Order(const char* pText) {
    static const char* const orders[] = { "/MUTE ", "/UNMUTE ", "/KICK " };
    const char* name;
    int order, i, at;

    for (order = 0; order < COUNT_OF(orders) && !SameStart(pText, orders[order]); order++) {
    }
    if (order == COUNT_OF(orders)) {
        Tell("/MUTE, /UNMUTE OR /KICK, AND A NAME", "");
        return;
    }
    name = pText + strlen(orders[order]);
    for (i = 0; i < gNumber_of_net_players; i++) {
        if (name[0] != '\0' && Session_SeatOfPlayer(i) < 0 && !Net_IsGone(i) && SameStart(gNet_players[i].player_name, name)) {
            break;
        }
    }
    if (i == gNumber_of_net_players) {
        Tell("NOBODY IS CALLED ", name);
        return;
    }
    at = MutedAt(gNet_players[i].ID);
    if (order == 0) {
        if (at < 0) {
            if (gMuted_count == COUNT_OF(gMuted)) {
                memmove(&gMuted[0], &gMuted[1], (COUNT_OF(gMuted) - 1) * sizeof(gMuted[0]));
                gMuted_count--;
            }
            gMuted[gMuted_count++] = gNet_players[i].ID;
        }
        Tell("NOW MUTED: ", gNet_players[i].player_name);
    } else if (order == 1) {
        if (at >= 0) {
            gMuted[at] = gMuted[--gMuted_count];
        }
        Tell("NOT MUTED ANY MORE: ", gNet_players[i].player_name);
    } else {
        Tell("THROWN OUT: ", gNet_players[i].player_name);
        Net_ThrowOut(i);
    }
}

void Chat_Say(const char* pText) {
    tNet_message* message;
    char text[TEXT_SIZE];
    int player = Session_PlayerOfSeat(gSeat_active);

    while (*pText == ' ') {
        pText++;
    }
    if (!Chat_Allowed() || pText[0] == '\0' || player < 0) {
        return;
    }
    snprintf(text, sizeof(text), "%s", pText);
    if (text[0] == '/' && gNet_mode == eNet_mode_host) {
        Order(text);
        return;
    }
    if (!Pay(&gHere[gSeat_active])) {
        NewTextHeadupSlot(eHeadupSlot_misc, 0, 1000, -kFont_MEDIUMHD, "NOT SO FAST");
        return;
    }
    Show(player, text);
    if (Session_IsOnline()) {
        message = NetBuildMessage(NETMSGID_CHAT, 0);
        message->contents.data.chat.player = gNet_players[player].ID;
        Text_Copy(message->contents.data.chat.text, sizeof(message->contents.data.chat.text), text);
        NetGuaranteedSendMessageToAllPlayers(gCurrent_net_game, message, NULL);
    }
}

// The host can throw out the players at other computers
static int MayThrowOut(int pPlayer) {

    return gNet_mode == eNet_mode_host && Session_IsOnline() && Session_SeatOfPlayer(pPlayer) < 0 && !Net_IsGone(pPlayer);
}

static int IsSure(int pPlayer) {

    return gSure_since != 0 && PDGetTotalTime() - gSure_since < SURE_FOR && gNet_players[pPlayer].ID == gSure_id;
}

// The list: a few that help, then those of the original (ABUSE.TXT, which everybody can change), then for the host whom to throw out. pPlayer: that
// player's number, else -1
static const char* PhraseFor(int pIndex, int* pPlayer) {
    static char text[TEXT_SIZE];
    int i;

    *pPlayer = -1;
    if (pIndex < COUNT_OF(gPhrases)) {
        return gPhrases[pIndex];
    }
    pIndex -= COUNT_OF(gPhrases);
    for (i = 0; i < COUNT_OF(gAbuse_text); i++) {
        if (gAbuse_text[i] != NULL && gAbuse_text[i][0] != '\0' && pIndex-- == 0) {
            return gAbuse_text[i];
        }
    }
    for (i = 0; i < gNumber_of_net_players; i++) {
        if (MayThrowOut(i) && pIndex-- == 0) {
            snprintf(text, sizeof(text), IsSure(i) ? "THROW OUT %.20s: SURE" : "THROW OUT %.20s", gNet_players[i].player_name);
            *pPlayer = i;
            return text;
        }
    }
    return NULL;
}

static const char* Phrase(int pIndex) {
    int player;

    return PhraseFor(pIndex, &player);
}

static int PhraseCount(void) {
    int n = 0;

    while (Phrase(n) != NULL) {
        n++;
    }
    return n;
}

// The list was let go
static void Choose(int pIndex) {
    int player;
    const char* text = PhraseFor(pIndex, &player);

    if (text == NULL) {
        return;
    }
    if (player < 0) {
        Chat_Say(text);
    } else if (IsSure(player)) {
        gSure_since = 0;
        Tell("THROWN OUT: ", gNet_players[player].player_name);
        Net_ThrowOut(player);
    } else {
        gSure_id = gNet_players[player].ID;
        gSure_since = PDGetTotalTime() | 1;
        Tell("CHOOSE IT ONCE MORE TO THROW OUT ", gNet_players[player].player_name);
    }
}

int Chat_IsOpen(void) {

    return gList_open;
}

void Chat_Close(void) {

    gList_open = 0;
    gList_down = 0;
}

int Chat_Input(int pRB, float pStick_y, int pUp, int pDown) {
    tU32 now = PDGetTotalTime();
    int way = pStick_y > 0.5f || pDown ? 1 : (pStick_y < -0.5f || pUp ? -1 : 0);
    int count, player;

    if (!pRB || !Chat_Allowed() || gEntering_message) {
        if (gList_open && !pRB && gList_choice >= 0) {
            Choose(gList_choice);
        }
        Chat_Close();
        return 0;
    }
    if (!gList_down) {
        gList_down = 1;
        gList_since = now;
    }
    if (!gList_open) {
        if (now - gList_since < HOLD) {
            return 0;
        }
        gList_open = 1;
        gList_choice = -1;
        gList_stepped = 0;
        for (count = PhraseCount() - 1; count >= 0; count--) { // the question is still open
            PhraseFor(count, &player);
            if (player >= 0 && IsSure(player)) {
                gList_choice = count;
            }
        }
    }
    if (way == 0) {
        gList_stepped = 0;
    } else if (gList_stepped == 0 || now - gList_stepped > STEP) {
        gList_stepped = now;
        count = PhraseCount();
        gList_choice = gList_choice < 0 ? (way > 0 ? 0 : count - 1) : (gList_choice + way + count) % count;
    }
    return 1;
}

// ---------------------------------------------------------------------------------------------------------------------
// drawing, in the race
// ---------------------------------------------------------------------------------------------------------------------

// Only what the font has
static void Fit(int pFont, char* p) {
    int c;

    for (; *p != '\0'; p++) {
        c = (unsigned char)*p;
        if (c < gFonts[pFont].offset || c >= gFonts[pFont].offset + gFonts[pFont].num_entries) {
            c = toupper(c);
        }
        *p = c < gFonts[pFont].offset || c >= gFonts[pFont].offset + gFonts[pFont].num_entries ? ' ' : (char)c;
    }
}

static int Width(int pFont, char* pText) {

    return pText[0] == '\0' ? 0 : DRTextWidth(&gFonts[pFont], pText);
}

static void Write(int pFont, int pX, int pY, char* pText) {

    if (pText[0] != '\0') {
        TransDRPixelmapText(gBack_screen, pX, pY, &gFonts[pFont], pText, gBack_screen->width);
    }
}

// As many words as go into the width; returns where the rest begins
static char* Row(int pFont, char* pText, int pWidth, char* pRow) {
    int n = strlen(pText);
    int k;

    for (;;) {
        memcpy(pRow, pText, n);
        pRow[n] = '\0';
        if (n <= 1 || Width(pFont, pRow) <= pWidth) {
            break;
        }
        for (k = n - 1; k > 0 && pText[k] != ' '; k--) {
        }
        n = k > 0 ? k : n - 1;
    }
    pText += n;
    while (*pText == ' ') {
        pText++;
    }
    return pText;
}

static void DrawLines(int pBottom) {
    char rows[4][TEXT_SIZE];
    char text[TEXT_SIZE];
    char name[32];
    char* p;
    int left = gBack_screen->width * 3 / 100;
    int font = kFont_NEWHITE;
    int name_font, indent, i, n;

    LoadFont(font);
    for (i = LINES - 1; i >= 0 && pBottom > gBack_screen->height / 4; i--) {
        if (gLines[i].name[0] == '\0' || PDGetTotalTime() - gLines[i].time > SHOWN_FOR) {
            continue;
        }
        name_font = gName_fonts[gLines[i].colour];
        LoadFont(name_font);
        Text_Copy(name, sizeof(name), gLines[i].name);
        Text_Copy(text, sizeof(text), gLines[i].text);
        Fit(name_font, name);
        Fit(font, text);
        indent = Width(name_font, name) + gFonts[font].height / 2;
        n = 0;
        for (p = text; *p != '\0' && n < COUNT_OF(rows);) {
            p = Row(font, p, gBack_screen->width - 2 * left - (n == 0 ? indent : 0), rows[n]);
            n++;
        }
        while (n-- > 0) {
            pBottom -= gFonts[font].height + 2;
            Write(font, left + (n == 0 ? indent : 0), pBottom, rows[n]);
        }
        Write(name_font, left, pBottom, name);
        pBottom -= 2;
    }
}

static void DrawList(void) {
    char text[TEXT_SIZE];
    int count = PhraseCount();
    int shown = MIN(count, AT_ONCE);
    int first, height, width, left, top, font, i;

    LoadFont(kFont_BLUEHEAD);
    LoadFont(kFont_ORANGHED);
    height = gFonts[kFont_BLUEHEAD].height + 3;
    while (shown > 3 && (shown + 1) * height > gBack_screen->height * 6 / 10) {
        shown--;
    }
    first = MAX(0, MIN(gList_choice - shown / 2, count - shown));
    width = 0;
    for (i = 0; i < count; i++) {
        snprintf(text, sizeof(text), "%s", Phrase(i));
        Fit(kFont_ORANGHED, text);
        width = MAX(width, Width(kFont_ORANGHED, text));
    }
    width = MIN(width, gBack_screen->width - 16);
    left = (gBack_screen->width - width) / 2;
    top = (gBack_screen->height - shown * height) / 2;
    for (i = 0; i < 2; i++) {
        DimRectangle(gBack_screen, left - 6, top - 4, left + width + 6, top + shown * height + 4, 1);
    }
    for (i = 0; i < shown; i++) {
        font = first + i == gList_choice ? kFont_ORANGHED : kFont_BLUEHEAD;
        snprintf(text, sizeof(text), "%s", Phrase(first + i));
        Fit(font, text);
        Write(font, left, top + i * height, text);
    }
}

static void DrawTyping(void) {
    char text[TEXT_SIZE + 1];
    char row[TEXT_SIZE + 1];
    char* p;
    int left = gBack_screen->width * 8 / 100;
    int height, top, i;

    LoadFont(kFont_NEWHITE);
    height = gFonts[kFont_NEWHITE].height + 2;
    top = gBack_screen->height / 2;
    snprintf(text, sizeof(text), "%.63s%s", &gString[20], PDGetTotalTime() & 512 ? "_" : "");
    Fit(kFont_NEWHITE, text);
    for (i = 0; i < 2; i++) {
        DimRectangle(gBack_screen, left - 6, top - 4, gBack_screen->width - left + 6, top + 4 * height + 4, 1);
    }
    Write(kFont_NEWHITE, left, top, GetMiscString(kMiscString_ENTER_MESSAGE));
    for (i = 1, p = text; i < 4 && *p != '\0'; i++) {
        p = Row(kFont_NEWHITE, p, gBack_screen->width - 2 * left, row);
        Write(kFont_NEWHITE, left, top + i * height, row);
    }
}

static void DrawHere(void) {

    DrawLines(gBack_screen->height * 62 / 100);
    if (gEntering_message) {
        DrawTyping();
    } else if (gList_open) {
        DrawList();
    }
}

void Chat_Draw(void) {
    int i;

    if (!Chat_Allowed() || !gProgram_state.racing || gAction_replay_mode) {
        return;
    }
    if (!Split_On()) {
        DrawHere();
        return;
    }
    for (i = 0; i < gSeat_count; i++) {
        if (!Seat_IsGone(i)) {
            Split_BeginOver(i);
            DrawHere();
            Split_End();
        }
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// the waiting room
// ---------------------------------------------------------------------------------------------------------------------

static void LobbyPads(void) {
    tHarness_gamepad pad;
    int i, device, from;

    for (i = 0; i < gSeat_count; i++) {
        device = gSeat_count > 1 ? SeatInput_Device(i, NULL) : Devices_FirstGamepad();
        from = Seat_Switch(i);
        if (Devices_ReadGamepad(device, &pad)) {
            Chat_Input((pad.buttons & eGamepad_right_shoulder) != 0, pad.right_y, 0, 0);
        }
        Seat_Switch(from);
    }
}

void Chat_Lobby(void) {

    if (!Chat_Allowed() || !Session_IsOnline()) {
        return;
    }
    if (!gEntering_message && KeyIsDown(KEYMAP_SEND_MESSAGE)) {
        UserSendMessage();
    }
    if (gEntering_message) {
        EdgeTriggerModeOff();
        EnterUserMessage();
        EdgeTriggerModeOn();
        memset(gKey_array, 0, sizeof(gKey_array)); // they are letters, and mean nothing to the screen
    }
    LobbyPads();
}

static void LobbyText(int pX, int pY, int pColour, const char* pText) {

    TransBrPixelmapText(gBack_screen, pX, pY, pColour, gFont_7, (char*)pText);
}

void Chat_DrawLobby(void) {
    static const int colours[COUNT_OF(gName_fonts)] = { 52, 201, 66, 247, 83, 4 };
    char text[TEXT_SIZE + 2];
    static br_pixelmap* before; // the places of the fifth and the sixth player are here. With so many, a message is only shown for a while
    int left = 40;
    int top = 127;
    int height = 9;
    int i, first, count, seat, y;

    for (seat = 0; seat < gSeat_count && !SEAT_VALUE(int, seat, gList_open); seat++) {
    }
    if (!Chat_Allowed() || (!gEntering_message && seat == gSeat_count && (gLines[LINES - 1].name[0] == '\0' || (gNumber_of_net_players > 4 && PDGetTotalTime() - gLines[LINES - 1].time > SHOWN_FOR)))) {
        if (before != NULL) {
            BrPixelmapRectangleCopy(gBack_screen, 36, top, before, 0, 0, before->width, before->height);
            BrPixelmapFree(before);
            before = NULL;
        }
        return;
    }
    if (before == NULL) {
        before = BrPixelmapAllocate(gBack_screen->type, 252, 4 * height + 1, NULL, BR_PMAF_NORMAL);
        BrPixelmapRectangleCopy(before, 0, 0, gBack_screen, 36, top, before->width, before->height);
    }
    BrPixelmapRectangleFill(gBack_screen, 36, top, 251, 4 * height + 1, 0);
    if (gEntering_message) {
        LobbyText(left, top, 83, GetMiscString(kMiscString_ENTER_MESSAGE));
        snprintf(text, sizeof(text), "%.63s%s", &gString[20], PDGetTotalTime() & 512 ? "_" : "");
        for (i = 0; BrPixelmapTextWidth(gBack_screen, gFont_7, &text[i]) > 244; i++) {
        }
        LobbyText(left, top + height, 4, &text[i]); // the end is what somebody who types looks at
        return;
    }
    if (seat < gSeat_count) {
        i = SEAT_VALUE(int, seat, gList_choice);
        count = PhraseCount();
        first = MAX(0, MIN(i - 1, count - 4));
        for (y = 0; y < 4 && first + y < count; y++) {
            LobbyText(left, top + y * height, first + y == i ? 83 : 4, Phrase(first + y));
        }
        return;
    }
    for (i = 0, y = top; i < LINES; i++) {
        if (gLines[i].name[0] != '\0') {
            snprintf(text, sizeof(text), "%.31s ", gLines[i].name);
            LobbyText(left, y, colours[gLines[i].colour], text);
            first = left + BrPixelmapTextWidth(gBack_screen, gFont_7, text);
            snprintf(text, sizeof(text), "%.*s", (int)sizeof(text) - 1, gLines[i].text);
            while (text[0] != '\0' && first + BrPixelmapTextWidth(gBack_screen, gFont_7, text) > left + 244) {
                text[strlen(text) - 1] = '\0';
            }
            LobbyText(first, y, 4, text);
            y += height;
        }
    }
}

#else

int Chat_Allowed(void) {
    return 0;
}

void Chat_GameBegins(void) {
}

void Chat_Say(const char* pText) {
}

void Chat_Received(const tNet_message_chat* pChat) {
}

int Chat_HostPassesOn(tPlayer_ID pSender) {
    return 0;
}

int Chat_Input(int pRB, float pStick_y, int pUp, int pDown) {
    return 0;
}

int Chat_IsOpen(void) {
    return 0;
}

void Chat_Close(void) {
}

void Chat_Draw(void) {
}

void Chat_Lobby(void) {
}

void Chat_DrawLobby(void) {
}

#endif
