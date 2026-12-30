#ifndef ST_PLAYER_STATUS_H
#define ST_PLAYER_STATUS_H

typedef enum { ST_PRESENT, ST_TYPING, ST_PAUSE_JEDI, ST_PAUSE_SITH, ST_AWAY } stActivity_t;

/* This is part of the cosmetic field, after the decimal saber color. Base
 * servers relay 15 characters per field. A status never truncates an outfit. */
static inline stActivity_t ST_ReadActivity(const char *color) {
    const char *p = color;
    if (!p || *p < '0' || *p > '9') return ST_PRESENT;
    while (*p >= '0' && *p <= '9') ++p;
    if (*p != '~') return ST_PRESENT;
    switch (p[1]) {
    case 't': return ST_TYPING;
    case 'j': return ST_PAUSE_JEDI;
    case 's': return ST_PAUSE_SITH;
    case 'a': return ST_AWAY;
    default: return ST_PRESENT;
    }
}

static inline char ST_ActivityLetter(stActivity_t state) {
    static const char letters[] = { 0, 't', 'j', 's', 'a' };
    return state >= ST_PRESENT && state <= ST_AWAY ? letters[state] : 0;
}
#endif
