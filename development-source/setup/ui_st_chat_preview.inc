// The engine draws the current match chat panel behind the Setup slider fade.
static bool SSUI_ChatSetting(int index){
 return index>=0 && index<SS_COUNT && !strcmp(ssSettings[index].group,"Chat") && ssSettings[index].tab==2;
}
