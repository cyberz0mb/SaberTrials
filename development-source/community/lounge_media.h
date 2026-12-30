#pragma once
#include <cstdint>
#include <string>
#include <vector>

// Empty for text messages. "discord" means resolve a linked Discord embed.
std::string STLoungeGIF(const std::string &word);
struct STLoungeTile {int shader=0; unsigned width=0,height=0;};
const char *STLoungeFrame(uint64_t id,const std::string &source,int clock,bool animate,STLoungeTile &tile);
struct STLoungeResult {std::string title,preview,share;};
struct STLoungeSearch {std::vector<STLoungeResult> items; std::string status; bool more=false;};
bool STLoungeHasCatalog();
int STLoungeGiphyMark();
int STLoungeTranslate(uint64_t id,const std::string &text,int from,int to,bool visible,std::string &translated);
void STLoungeSearchStart(const std::string &query,int offset);
const STLoungeSearch &STLoungeSearchPoll();
void STLoungeClearGIF();
void STLoungeShutdownGIF();
bool STLoungeOpenGiphy();
