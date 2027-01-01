#pragma once
// The pop-up that asks every player for their vote.
void STVote_Draw();
void STVote_Command(const char *command);
bool STVote_Key(int key, bool repeated);
bool STVote_Mouse(int dx, int dy);
