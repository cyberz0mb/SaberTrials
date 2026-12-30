#ifndef ST_CHAT_APPEARANCE_H
#define ST_CHAT_APPEARANCE_H
/* 0 follows the player's menu theme, 1 selects Classic, 2 selects Saber Trials. */
static inline int ST_ChatUsesClassic(int appearance, int menuTheme) {
    return appearance == 1 || (appearance != 2 && menuTheme == 0);
}
#endif
