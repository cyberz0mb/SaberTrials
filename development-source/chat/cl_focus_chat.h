#pragma once
void STChat_Open(int channel, int target);
void STChat_Draw();
void STChat_Reset();
void STChat_Mouse(int dx, int dy);
bool STChat_Key(int key);
bool STChat_Send();
void STChat_FinishInput();
void STChat_ClanMessage(int slot, const char *message);
void STChat_Notice(const char *message);
void STChat_PlayerLeft(int slot);
void STChat_DefaultKeys();
bool STChat_IsCycleKey(int key);
