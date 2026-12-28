// dethrace-wide: writes and reads every kind of network message (netcodec.h). One function does both ways, so they cannot differ. A new message: a case in
// Codec_Contents, and NET_PROTOCOL counts up

#include "netcodec.h"
#include "globvars.h"
#include "globvrpb.h"
#include "graphics.h"
#include "seat.h"
#include "weather.h"
#include <math.h>
#include <stddef.h>
#include <string.h>

void Codec_StartWriting(tCodec* c, void* pData, int pSize) {

    c->data = pData;
    c->size = pSize;
    c->at = 0;
    c->writing = 1;
    c->bad = 0;
}

void Codec_StartReading(tCodec* c, const void* pData, int pSize) {

    Codec_StartWriting(c, (void*)pData, pSize);
    c->writing = 0;
}

int Codec_Done(const tCodec* c) {
    return !c->bad && c->at == c->size;
}

static tU32 Bytes(tCodec* c, tU32 pValue, int pCount) {
    tU32 value = 0;
    int i;

    if (c->bad || c->size - c->at < pCount) {
        c->bad = 1;
        return 0;
    }
    for (i = 0; i < pCount; i++) {
        if (c->writing) {
            c->data[c->at++] = (tU8)(pValue >> (8 * i));
        } else {
            value |= (tU32)c->data[c->at++] << (8 * i);
        }
    }
    return c->writing ? pValue : value;
}

void Codec_U8(tCodec* c, tU8* p) {
    *p = (tU8)Bytes(c, *p, 1);
}

void Codec_U16(tCodec* c, tU16* p) {
    *p = (tU16)Bytes(c, *p, 2);
}

void Codec_U32(tCodec* c, tU32* p) {
    *p = Bytes(c, *p, 4);
}

void Codec_Int(tCodec* c, int* p, int pLowest, int pHighest) {
    tU32 range = (tU32)pHighest - (tU32)pLowest;
    tU32 value = (tU32)*p - (tU32)pLowest;

    if (c->writing && value > range) {
        c->bad = 1;
        return;
    }
    value = Bytes(c, value, range < 0x100 ? 1 : range < 0x10000 ? 2
                                                                : 4);
    if (value > range) {
        c->bad = 1;
        value = 0;
    }
    *p = (int)(value + (tU32)pLowest);
}

static void Any(tCodec* c, int* p) {
    *p = (int)Bytes(c, (tU32)*p, 4);
}

static void ID(tCodec* c, tPlayer_ID* p) {
    *p = Bytes(c, *p, 4);
}

void Codec_Float(tCodec* c, float* p) {
    tU32 bits;
    float value = *p;

    memcpy(&bits, &value, 4);
    bits = Bytes(c, bits, 4);
    memcpy(&value, &bits, 4);
    // Not a number and endless ones make the physics fail; the biggest map is far smaller than this
    if (!(value > -1e9f && value < 1e9f)) {
        c->bad = 1;
        value = 0.0f;
    }
    *p = value;
}

// What is too much for the game: a place far outside every map, a car as fast as a shot. Shortened instead of refused, on both sides
static void Limit(float* p, float pMost) {
    *p = *p > pMost ? pMost : *p < -pMost ? -pMost
                                          : *p;
}

static void Place(tCodec* c, float* p) {

    Codec_Float(c, p);
    if (!c->writing) {
        Limit(p, 100000.0f);
    }
}

static void Dent(tCodec* c, float* p) {

    Codec_Float(c, p);
    if (!c->writing) {
        Limit(p, 100.0f);
    }
}

// 16 bits: exact to 1/2000 of the value, up to 65000. For speeds.
static void Half(tCodec* c, float* p) {
    float value = *p;
    tU32 bits;
    int e;
    float m;

    if (c->writing) {
        if (value != value) {
            c->bad = 1;
            return;
        }
        m = frexpf(fabsf(value), &e); // 0.5 <= m < 1
        if (m == 0.0f || e < -13) {
            bits = 0;
        } else if (e > 16) {
            bits = 30 << 10 | 1023;
        } else {
            bits = (tU32)((e + 14) << 10) + (tU32)((m - 0.5f) * 2048.0f + 0.5f); // rounding up into the next exponent is right too
            if (bits > (30 << 10 | 1023)) {
                bits = 30 << 10 | 1023;
            }
        }
        Bytes(c, bits | (value < 0.0f && bits != 0 ? 0x8000 : 0), 2);
        return;
    }
    bits = Bytes(c, 0, 2);
    e = bits >> 10 & 31;
    if (e == 31) {
        c->bad = 1;
        e = 0;
    }
    value = e == 0 ? 0.0f : ldexpf((bits & 1023) / 2048.0f + 0.5f, e - 14);
    *p = e != 0 && bits & 0x8000 ? -value : value; // no -0
}

static void Speed(tCodec* c, float* p) { // of a car: m/s and turns are far below this

    Half(c, p);
    if (!c->writing) {
        Limit(p, 1024.0f);
    }
}

static void Direction(tCodec* c, float* p) { // -1 to 1
    int value = 0;

    if (c->writing) {
        if (!(*p >= -1.01f && *p <= 1.01f)) {
            c->bad = 1;
            return;
        }
        value = (int)lroundf(*p * 32000.0f);
        value = value < -32000 ? -32000 : value > 32000 ? 32000
                                                        : value;
    }
    Codec_Int(c, &value, -32000, 32000);
    if (!c->writing) {
        *p = value / 32000.0f;
    }
}

static void Vector(tCodec* c, br_vector3* p, void (*pHow)(tCodec*, float*)) {
    int i;

    for (i = 0; i < 3; i++) {
        pHow(c, &p->v[i]);
    }
}

static void Matrix(tCodec* c, br_matrix34* p) {
    int i;
    int j;

    for (i = 0; i < 4; i++) {
        for (j = 0; j < 3; j++) {
            Place(c, &p->m[i][j]);
        }
    }
}

// Place and heading of something that is a turned, but not stretched
static void Reduced(tCodec* c, tReduced_matrix* p) {

    Vector(c, &p->row1, Direction);
    Vector(c, &p->row2, Direction);
    Vector(c, &p->translation, Place);
}

// The drawing takes a character as the number of a picture in the font, and from 224 on as "go on in another font", without looking
static void Clean(char* p, int pFonts) {
    unsigned char* s = (unsigned char*)p;
    unsigned char* to = s;

    for (; *s != '\0'; s++) {
        if (*s >= 224) {
            if (pFonts && 256 - *s < COUNT_OF(gFonts) && gFonts[256 - *s].images != NULL) {
                *to++ = *s;
            }
        } else {
            *to++ = *s >= ' ' && *s < 127 ? *s : '?';
        }
    }
    memset(to, 0, s - to); // what was left out shortens the text
    *to = '\0';
}

static void Text(tCodec* c, char* p, int pSize, int pFonts) {
    int length = 0;
    int i;

    if (c->writing) {
        while (length < pSize - 1 && p[length] != '\0') {
            length++;
        }
    }
    Codec_Int(c, &length, 0, pSize - 1);
    for (i = 0; i < length; i++) {
        p[i] = (char)Bytes(c, (tU8)p[i], 1);
        if (p[i] == '\0') { // the text would end before its length
            c->bad = 1;
        }
    }
    if (!c->writing) {
        p[c->bad ? 0 : length] = '\0';
        Clean(p, pFonts);
    }
}

void Codec_Text(tCodec* c, char* p, int pSize) {
    Text(c, p, pSize, 0);
}

static int LastCar(void) {
    return gNumber_of_racers > 0 ? gNumber_of_racers - 1 : 99;
}

static int LastRace(void) {
    return gNumber_of_races > 0 ? gNumber_of_races - 1 : COUNT_OF(gRace_list) - 1;
}

// An address says nothing at another computer. The number of the computer does; gLink_online keeps it where the address was (netonline.c).
static void Computer(tCodec* c, tPD_net_player_info* p) {
#if _MSC_VER != 1020
    int computer = (int)p->addr_in.address;

    Codec_Int(c, &computer, 0, 255);
    if (!c->writing) {
        p->addr_in.address = computer;
        p->addr_in.port = 0;
    }
#endif
}

static void Player(tCodec* c, tNet_game_player_info* p) {
    int status = p->player_status;

    if (!c->writing) {
        memset(p, 0, sizeof(*p));
    }
    Computer(c, &p->pd_net_info);
    Codec_Int(c, &p->host, 0, 1);
    ID(c, &p->ID);
    Codec_Text(c, p->player_name, sizeof(p->player_name));
    Codec_Int(c, &status, ePlayer_status_unknown, ePlayer_status_action_replay);
    p->player_status = status;
    Codec_Int(c, &p->car_index, -1, LastCar());
    Codec_Int(c, &p->next_car_index, -1, LastCar());
    Codec_Int(c, &p->grid_index, -1, 255);
    Codec_Int(c, &p->grid_position_set, 0, 1);
    Codec_Int(c, &p->opponent_list_index, 0, COUNT_OF(gNet_players) - 1);
    Codec_Int(c, &p->awaiting_confirmation, 0, 1);
    Any(c, &p->score);
    Any(c, &p->credits);
    Any(c, &p->wasted);
    Codec_Int(c, &p->wasteage_attributed, 0, 1);
    Codec_Int(c, &p->name_not_clipped, 0, 1);
    Codec_Int(c, &p->race_stuff_initialised, 0, 1);
    Any(c, &p->played);
    Any(c, &p->won);
    Any(c, &p->games_score);
    Codec_Int(c, &p->last_score_index, 0, COUNT_OF(gNet_players) - 1);
    Matrix(c, &p->initial_position);
    if (!c->writing) {
        p->reposition_time = 0;
        p->last_waste_message = 0;
        p->car = NULL;
    }
}

static void Options(tCodec* c, tNet_game_options* p) {
    int sequence = p->race_sequence_type;
    int cars = p->car_choice;

    Codec_Int(c, &p->show_players_on_map, 0, 1);
    Codec_Int(c, &p->show_peds_on_map, 0, 1);
    Codec_Int(c, &p->enable_text_messages, 0, 1);
    Codec_Int(c, &p->show_powerups_on_map, 0, 1);
    Codec_Int(c, &p->powerup_respawn, 0, 1);
    Codec_Int(c, &p->open_game, 0, 1);
    Codec_Int(c, &p->starting_money_index, 0, COUNT_OF(gInitial_net_credits) - 1);
    Codec_Int(c, &p->grid_start, 0, 1);
    Any(c, &p->race_end_target);
    Codec_Int(c, &p->random_car_choice, 0, 1);
    Codec_Int(c, &sequence, eNet_sequence_sequential, eNet_sequence_random);
    Codec_Int(c, &cars, eNet_car_frankie, eNet_car_all);
    p->race_sequence_type = sequence;
    p->car_choice = cars;
}

static void Details(tCodec* c, tNet_game_details* p) {
    int stage = p->status.stage;
    int type = p->type;

    if (!c->writing) {
        memset(p, 0, sizeof(*p));
    }
    Codec_Text(c, p->host_name, sizeof(p->host_name));
    ID(c, &p->host_ID);
    Codec_Int(c, &p->num_players, 0, COUNT_OF(gNet_players));
    Codec_Int(c, &p->start_race, 0, 255);
    Codec_Int(c, &p->no_races_yet, 0, 1);
    Codec_Int(c, &stage, eNet_game_starting, eNet_game_playing);
    p->status.stage = stage;
    Options(c, &p->options);
    Codec_Int(c, &type, 0, eNet_game_type_count - 1);
    p->type = type;
}

static void Controls(tCodec* c, tCar_controls* p) {
    tU16 bits = p->left | p->right << 1 | p->acc << 2 | p->dec << 3 | p->brake << 4 | p->up << 5 | p->down << 6 | p->holdw << 7 | p->backwards << 8
        | p->change_up << 9 | p->change_down << 10 | p->horn << 11;
    tU8 acc = (tU8)p->joystick_acc;
    tU8 dec = (tU8)p->joystick_dec;

    Codec_U8(c, &acc);
    Codec_U8(c, &dec);
    Codec_U16(c, &bits);
    if (!c->writing) {
        memset(p, 0, sizeof(*p));
        p->joystick_acc = (signed char)acc;
        p->joystick_dec = (signed char)dec;
        p->left = bits & 1;
        p->right = bits >> 1 & 1;
        p->acc = bits >> 2 & 1;
        p->dec = bits >> 3 & 1;
        p->brake = bits >> 4 & 1;
        p->up = bits >> 5 & 1;
        p->down = bits >> 6 & 1;
        p->holdw = bits >> 7 & 1;
        p->backwards = bits >> 8 & 1;
        p->change_up = bits >> 9 & 1;
        p->change_down = bits >> 10 & 1;
        p->horn = bits >> 11 & 1;
    }
}

static void Damage(tCodec* c, tU8* p) {
    int i;
    int level;

    for (i = 0; i < 12; i++) {
        level = p[i] < 100 ? p[i] : 100;
        Codec_Int(c, &level, 0, 100);
        p[i] = (tU8)level;
    }
}

// The two directions of a car have to be ones: the physics divides by what comes out of them
static int IsHeading(const tReduced_matrix* p) {
    const float* a = p->row1.v;
    const float* b = p->row2.v;
    float aa = a[0] * a[0] + a[1] * a[1] + a[2] * a[2];
    float bb = b[0] * b[0] + b[1] * b[1] + b[2] * b[2];
    float ab = a[0] * b[0] + a[1] * b[1] + a[2] * b[2];

    return aa > 0.5f && aa < 1.5f && bb > 0.5f && bb < 1.5f && ab > -0.5f && ab < 0.5f;
}

static void Car(tCodec* c, tNet_message_mechanics_info* p, int pSize) {
    int wheels = c->writing && (pSize == 0 || pSize == sizeof(*p));
    tU16 curvature = (tU16)p->curvature;
    int i;

    ID(c, &p->ID);
    Codec_U32(c, &p->time);
    Reduced(c, &p->mat);
    if (!c->writing && !IsHeading(&p->mat)) {
        c->bad = 1;
        return;
    }
    Vector(c, &p->v, Speed);
    Vector(c, &p->omega, Speed);
    for (i = 0; i < COUNT_OF(p->d); i++) {
        Codec_U8(c, &p->d[i]);
    }
    Controls(c, &p->keys);
    Codec_U32(c, &p->cc_coll_time);
    Codec_U16(c, &curvature);
    p->curvature = (tS16)curvature;
    Codec_U16(c, &p->revs);
    Half(c, &p->front);
    Half(c, &p->back);
    Codec_U32(c, &p->repair_time);
    Damage(c, p->damage);
    Codec_U16(c, &p->powerups);
    Codec_Int(c, &wheels, 0, 1);
    for (i = 0; wheels && i < COUNT_OF(p->wheel_dam_offset); i++) {
        Half(c, &p->wheel_dam_offset[i]);
    }
    if (!c->writing) {
        p->contents_size = wheels ? sizeof(*p) : offsetof(tNet_message_mechanics_info, wheel_dam_offset); // CopyMechanics goes by it
    }
}

static void Cop(tCodec* c, tNet_message_cop_info* p) {
    int i;

    Codec_U32(c, &p->ID);
    Codec_U32(c, &p->time);
    Reduced(c, &p->mat);
    Vector(c, &p->v, Speed);
    Vector(c, &p->omega, Speed);
    Half(c, &p->curvature);
    for (i = 0; i < COUNT_OF(p->d); i++) {
        Half(c, &p->d[i]);
    }
    Damage(c, p->damage);
    Codec_U8(c, &p->flags);
}

static void Pedestrian(tCodec* c, tNet_message_pedestrian* p) {
    int index = p->index;

    Codec_U8(c, (tU8*)&p->action_instruction);
    Codec_U8(c, (tU8*)&p->flags);
    Codec_Int(c, &index, 0, 32767);
    p->index = (tS16)index;
    Vector(c, &p->pos, Place);
    Speed(c, &p->speed);
    if (p->flags & 0x20) {
        Vector(c, &p->to_pos, Place);
    }
    if (p->flags & 0x40) {
        Vector(c, &p->offset, Speed);
        ID(c, &p->murderer);
        Codec_U32(c, &p->respawn_time_or_spin_period);
        Codec_U8(c, (tU8*)&p->frame);
    } else if (!c->writing) {
        p->murderer = -1;
    }
}

static void StartRace(tCodec* c, tNet_message_start_race* p) {
    int i;

    Codec_Int(c, &p->car_count, -1, COUNT_OF(p->car_list));
    Codec_Int(c, &p->racing, 0, 1);
    Codec_Int(c, &p->next_race, -1, LastRace());
    for (i = 0; !c->bad && i < (p->car_count < 0 ? 1 : p->car_count); i++) {
        Codec_Int(c, &p->car_list[i].index, 0, COUNT_OF(gNet_players) - 1);
        Codec_Int(c, &p->car_list[i].next_car_index, -1, LastCar());
        Matrix(c, &p->car_list[i].mat);
    }
    Codec_Int(c, &p->opponent_count, 0, COUNT_OF(p->opponents));
    for (i = 0; !c->bad && i < p->opponent_count; i++) {
        Codec_Int(c, &p->opponents[i].index, 0, LastCar());
        Matrix(c, &p->opponents[i].mat);
    }
}

static void Weather(tCodec* c, tU8* pWeather) {

    Codec_U8(c, pWeather);
    if (*pWeather > eWeather_rain) {
        *pWeather = eWeather_none;
        c->bad = 1;
    }
}

void Codec_Contents(tCodec* c, tNet_contents* pContents, int pSize) {
    tNet_message_type type = pContents->header.type;
    int value;
    int i;

    Codec_U8(c, &type);
    if (!c->writing) {
        memset(pContents, 0, sizeof(*pContents));
        pContents->header.type = type;
        pContents->header.contents_size = (tU8)sizeof(*pContents);
    }
    if (c->bad) {
        return;
    }
    switch (type) {
    case NETMSGID_SENDMEDETAILS:
    case NETMSGID_CARDETAILSREQ:
    case NETMSGID_LEAVE:
    case NETMSGID_HOSTICIDE:
    case NETMSGID_HOSTQUERY:
        break;
    case NETMSGID_DETAILS:
        Details(c, &pContents->data.details.details);
        break;
    case NETMSGID_JOIN:
        Codec_Int(c, &pContents->data.join.group_count, 1, MAX_SEATS);
        Codec_Int(c, &pContents->data.join.group_index, 0, c->bad ? 0 : pContents->data.join.group_count - 1);
        Player(c, &pContents->data.join.player_info);
        break;
    case NETMSGID_NEWPLAYERLIST:
        Codec_Int(c, &pContents->data.player_list.number_of_players, -1 - COUNT_OF(gNet_players), COUNT_OF(gNet_players));
        if (pContents->data.player_list.number_of_players > 0) { // else it means: you cannot join
            Codec_Int(c, &pContents->data.player_list.this_index, 0, pContents->data.player_list.number_of_players - 1);
            Any(c, &pContents->data.player_list.batch_number);
            Player(c, &pContents->data.player_list.player);
        }
        break;
    case NETMSGID_CARDETAILS:
        Codec_Int(c, &pContents->data.car_details.count, 0, COUNT_OF(pContents->data.car_details.details));
        for (i = 0; !c->bad && i < pContents->data.car_details.count; i++) {
            Codec_Int(c, &pContents->data.car_details.details[i].car_index, -1, LastCar());
            Codec_Text(c, pContents->data.car_details.details[i].owner, sizeof(pContents->data.car_details.details[i].owner));
        }
        break;
    case NETMSGID_RACEOVER:
        value = pContents->data.race_over.reason;
        Codec_Int(c, &value, eRace_not_over_yet, eRace_over_count - 1);
        pContents->data.race_over.reason = value;
        break;
    case NETMSGID_STATUSREPORT:
        value = pContents->data.report.status;
        Codec_Int(c, &value, ePlayer_status_unknown, ePlayer_status_action_replay);
        pContents->data.report.status = value;
        break;
    case NETMSGID_STARTRACE:
        StartRace(c, &pContents->data.start_race);
        break;
    case NETMSGID_HEADUP:
        Text(c, pContents->data.headup.text, sizeof(pContents->data.headup.text), 1);
        break;
    case NETMSGID_HOSTREPLY:
        Codec_Int(c, &pContents->data.heres_where_we_at.race_has_started, 0, 1);
        Codec_Int(c, &pContents->data.heres_where_we_at.race_index, 0, LastRace());
        Codec_Int(c, &pContents->data.heres_where_we_at.pending_race, -1, LastRace());
        break;
    case NETMSGID_MECHANICS:
        Car(c, &pContents->data.mech, pSize);
        break;
    case NETMSGID_NONCAR_INFO:
        Codec_U32(c, &pContents->data.non_car.ID);
        Codec_U32(c, &pContents->data.non_car.time);
        Reduced(c, &pContents->data.non_car.mat);
        Vector(c, &pContents->data.non_car.v, Speed);
        Vector(c, &pContents->data.non_car.omega, Speed);
        Codec_U16(c, &pContents->data.non_car.flags);
        break;
    case NETMSGID_NONCARPOSITION:
        Codec_U32(c, &pContents->data.non_car_position.ID);
        Matrix(c, &pContents->data.non_car_position.mat);
        Codec_U16(c, &pContents->data.non_car_position.flags);
        break;
    case NETMSGID_COPINFO:
        Cop(c, &pContents->data.cop_info);
        break;
    case NETMSGID_TIMESYNC:
        Any(c, &pContents->data.time_sync.race_start_time);
        Weather(c, &pContents->data.time_sync.weather);
        break;
    case NETMSGID_WEATHER:
        Weather(c, &pContents->data.weather.weather);
        break;
    case NETMSGID_CONFIRM:
    case NETMSGID_DISABLECAR:
    case NETMSGID_ENABLECAR:
        ID(c, &pContents->data.confirm.player);
        break;
    case NETMSGID_POWERUP:
        value = pContents->data.powerup.event;
        ID(c, &pContents->data.powerup.player);
        Codec_Int(c, &pContents->data.powerup.powerup_index, 0, 255);
        Codec_U32(c, &pContents->data.powerup.time_left);
        Codec_Int(c, &value, ePowerup_gained, ePowerup_lost);
        pContents->data.powerup.event = value;
        break;
    case NETMSGID_RECOVER:
        Codec_U32(c, &pContents->data.recover.ID);
        Any(c, &pContents->data.recover.time_to_recover);
        break;
    case NETMSGID_SCORES:
        Any(c, &pContents->data.scores.general_score);
        for (i = 0; i < COUNT_OF(pContents->data.scores.scores); i++) {
            Any(c, &pContents->data.scores.scores[i]);
        }
        break;
    case NETMSGID_GAMESCORES:
        for (i = 0; i < COUNT_OF(pContents->data.game_scores.scores); i++) {
            Any(c, &pContents->data.game_scores.scores[i].played);
            Any(c, &pContents->data.game_scores.scores[i].won);
            Any(c, &pContents->data.game_scores.scores[i].score);
        }
        break;
    case NETMSGID_WASTED:
        ID(c, &pContents->data.wasted.victim);
        ID(c, &pContents->data.wasted.culprit);
        break;
    case NETMSGID_PEDESTRIAN:
        Pedestrian(c, &pContents->data.pedestrian);
        break;
    case NETMSGID_GAMEPLAY:
        value = pContents->data.gameplay.mess;
        Codec_Int(c, &value, eNet_gameplay_checkpoint, eNet_gameplay_earn_credits);
        pContents->data.gameplay.mess = value;
        Codec_U32(c, &pContents->data.gameplay.param_1);
        Codec_U32(c, &pContents->data.gameplay.param_2);
        Codec_U32(c, &pContents->data.gameplay.param_3);
        Codec_U32(c, &pContents->data.gameplay.param_4);
        break;
    case NETMSGID_OILSPILL:
        ID(c, &pContents->data.oil_spill.player);
        Dent(c, &pContents->data.oil_spill.full_size);
        Dent(c, &pContents->data.oil_spill.grow_rate);
        Dent(c, &pContents->data.oil_spill.current_size);
        break;
    case NETMSGID_CRUSHPOINT:
        ID(c, &pContents->data.crush.id);
        Codec_U16(c, &pContents->data.crush.vertex);
        Vector(c, &pContents->data.crush.energy_vector, Dent);
        break;
    case NETMSGID_CHAT:
        ID(c, &pContents->data.chat.player);
        Text(c, pContents->data.chat.text, sizeof(pContents->data.chat.text), 0);
        break;
    default: // NETMSGID_GUARANTEEREPLY too: the connection takes care of that
        c->bad = 1;
        break;
    }
}

int Codec_ClientMaySay(const tNet_contents* pContents, tPlayer_ID* pWho) {

    *pWho = 0;
    switch (pContents->header.type) {
    case NETMSGID_SENDMEDETAILS:
    case NETMSGID_JOIN:
    case NETMSGID_LEAVE:
    case NETMSGID_CARDETAILSREQ:
    case NETMSGID_HOSTQUERY:
    case NETMSGID_STATUSREPORT:
    case NETMSGID_HEADUP:
    case NETMSGID_WASTED: // whoever sees it first says it, also about others
    case NETMSGID_PEDESTRIAN:
    case NETMSGID_WEATHER:
        return 1;
    case NETMSGID_CRUSHPOINT:
        *pWho = pContents->data.crush.id;
        return 1;
    case NETMSGID_CHAT:
        *pWho = pContents->data.chat.player;
        return 1;
    case NETMSGID_MECHANICS:
        *pWho = pContents->data.mech.ID;
        return 1;
    case NETMSGID_RECOVER:
        *pWho = pContents->data.recover.ID;
        return 1;
    case NETMSGID_POWERUP:
        *pWho = pContents->data.powerup.player;
        return 1;
    case NETMSGID_OILSPILL:
        *pWho = pContents->data.oil_spill.player;
        return 1;
    case NETMSGID_CONFIRM:
        *pWho = pContents->data.confirm.player;
        return 1;
    case NETMSGID_GAMEPLAY:
        return pContents->data.gameplay.mess == eNet_gameplay_suicide;
    default:
        return 0;
    }
}

int Codec_NeedsGuarantee(tNet_message_type pType) {

    switch (pType) {
    case NETMSGID_MECHANICS:
    case NETMSGID_NONCAR_INFO:
    case NETMSGID_COPINFO:
    case NETMSGID_TIMESYNC:
    case NETMSGID_RECOVER:
    case NETMSGID_SCORES:
    case NETMSGID_PEDESTRIAN: // the ones that count are sent guaranteed by pedestrn.c itself
        return 0;
    default:
        return 1;
    }
}
