/* Compact optional player identity, shared by the menu, engine and game modules. */
#ifndef ST_PROFILE_CARD_H
#define ST_PROFILE_CARD_H
#include <stddef.h>
#include <string.h>
#include <stdio.h>
#define ST_CARD_LABEL 25
#define ST_CARD_WIRE 128
#define ST_CARD_GOLD 0xffce67u
typedef struct {
    char region[3];
    unsigned styles, left, badge, rgb;
    char clan[ST_CARD_LABEL], team[ST_CARD_LABEL];
} stProfileCard;
static int STCardHex(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}
static int STCardSafe(unsigned char c) {
    return c >= 32 && c != 127 && c != '^' && c != '"' && c != '\\' && c != ';';
}
static int STCardLabel(const char **input, char *out, char terminator) {
    size_t used = 0;
    const char *s = *input;
    while (*s && *s != terminator) {
        int a = STCardHex(s[0]), b = STCardHex(s[1]);
        if (a < 0 || b < 0 || used >= ST_CARD_LABEL - 1 || !STCardSafe((unsigned char)(16*a+b))) return 0;
        out[used++] = (char)(16*a+b);
        s += 2;
    }
    out[used] = 0;
    if (*s != terminator) return 0;
    *input = terminator ? s+1 : s;
    return 1;
}
static int STCardRead(const char *wire, stProfileCard *out) {
    stProfileCard card = {0};
    const char *p;
    if (!wire || strlen(wire) < 10 || strlen(wire) >= ST_CARD_WIRE ||
        wire[1] != '.' || wire[4] != '.') return 0;
    if (wire[2] != '-' || wire[3] != '-') {
        if (wire[2] < 'A' || wire[2] > 'Z' || wire[3] < 'A' || wire[3] > 'Z') return 0;
        memcpy(card.region, wire+2, 2);
    }
    if (wire[5] < '0' || wire[5] > '7' || wire[6] < '0' || wire[6] > '1') return 0;
    card.styles = wire[5]-'0'; card.left = wire[6]-'0';
    if (wire[0]=='1') {
        if (wire[7] < '0' || wire[7] > '6' || wire[8]!='.') return 0;
        card.badge=wire[7]-'0'; card.rgb=ST_CARD_GOLD; p=wire+9;
    } else if (wire[0]=='2') {
        int i;
        if(strlen(wire)<21 || wire[7]!='.' || wire[12]!='.' || wire[19]!='.') return 0;
        for(i=8;i<19;i++){
            int v;if(i==12)continue;
            v=STCardHex(wire[i]);if(v<0)return 0;
            if(i<12)card.badge=(card.badge<<4)|v;
            else card.rgb=(card.rgb<<4)|v;
        }
        p=wire+20;
    } else return 0;
    if (!STCardLabel(&p, card.clan, '.') || !STCardLabel(&p, card.team, 0)) return 0;
    /* Retired choices load as Off. Other profile fields and collection IDs survive. */
    if ((card.badge >= 1 && card.badge <= 6) || (card.badge >= 16 && card.badge <= 29) || card.badge == 0x0710)
        card.badge = 0;
    *out = card;
    return 1;
}
static void STCardWrite(const stProfileCard *card, char out[ST_CARD_WIRE]) {
    static const char hex[] = "0123456789abcdef";
    const char *labels[2] = {card->clan,card->team};
    int field, i, n = 9;
    memcpy(out, "1.--.000.", 9);
    if (card->region[0]) memcpy(out+2,card->region,2);
    out[5]=(char)('0'+(card->styles & 7)); out[6]=(char)('0'+(card->left != 0));
    if(card->badge<=6 && card->rgb==ST_CARD_GOLD) out[7]=(char)('0'+card->badge);
    else {
        out[0]='2';out[7]='.';
        for(i=0;i<4;i++)out[8+i]=hex[(card->badge>>(12-4*i))&15];
        out[12]='.';
        for(i=0;i<6;i++)out[13+i]=hex[(card->rgb>>(20-4*i))&15];
        out[19]='.';n=20;
    }
    for (field=0; field<2; ++field) {
        if (field) out[n++]='.';
        for (i=0; i<ST_CARD_LABEL-1 && labels[field][i]; ++i) {
            unsigned char c=(unsigned char)labels[field][i];
            if (STCardSafe(c)) {out[n++]=hex[c>>4]; out[n++]=hex[c&15];}
        }
    }
    out[n]=0;
}
#endif
