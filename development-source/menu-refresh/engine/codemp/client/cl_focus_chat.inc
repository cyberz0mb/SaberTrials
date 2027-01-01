#include "cl_focus_chat.h"
#include "cl_st_console_pad.h"
#include "st_chat_appearance.h"
#include <deque>
#include <array>
#include <ctime>

namespace focusChat {
enum Channel { Public, Team, Private, Clan, Discord, Count };
const char *const labels[] = {"Public","Team","Private","Clan","Discord"};
const char *const colors[] = {"^2","^5","^6","^8","^7"};
struct Entry {
    std::string original, translated, body;
    std::string pendingBody;
    unsigned submittedAt = 0;
    bool echoOverdue = false;
    uint64_t id = 0;
    char stamp[8] = {};
    unsigned ticket = 0;
    int language = 0, source = -1, rows = 0;
    float lastWidth = 0, lastScale = 0;
    bool showingTranslation = false, showingBoth = false, preserveScroll = false;
};
struct ChannelState {
    std::deque<Entry> history;
    field_t draft = {};
    int offset = 0;
};
static std::array<ChannelState,Count> channels;
static bool hasPendingPublic;
struct Notification {
    Channel channel;
    uint64_t id;
    unsigned arrived;
    std::string discordText;
};
static std::deque<Notification> notifications;
static uint64_t nextId;
static void notify(Channel channel, uint64_t id, const std::string &discordText = {}) {
    if (cls.state != CA_ACTIVE || (Key_GetCatcher() & KEYCATCH_MESSAGE) ||
        Cvar_VariableIntegerValue("cg_chatBox") <= 0) return;
    if (notifications.size() >= 6) notifications.pop_front();
    notifications.push_back({channel, id, static_cast<unsigned>(cls.realtime), discordText});
}
static void clearNotifications(Channel channel, uint64_t id = 0) {
    notifications.erase(std::remove_if(notifications.begin(), notifications.end(),
        [=](const Notification &n) { return n.channel == channel && (!id || n.id == id); }),
        notifications.end());
}
static Channel active = Public;
static float mouseX = 72, mouseY = 292;
static int target = -1;
static std::string targetName, notice;
static int openedAt, switchedAt;
static float tabX=-1;
static unsigned nextTicket;
static std::string nextBody;
static int nextLanguage, nextSource;
static void stamp(Entry &entry, std::time_t when) {
    std::tm local = {};
#ifdef _WIN32
    if (localtime_s(&local, &when)) return;
#else
    if (!localtime_r(&when, &local)) return;
#endif
    std::strftime(entry.stamp, sizeof(entry.stamp), "[%H:%M]", &local);
}

struct Scrollbar {
    int limit = 0;
    float top = 0, span = 0, thumb = 0, grab = -1;
    float thumbTop(int offset) const {
        return top + (span - thumb) * (1.f - offset / (float)limit);
    }
};
static Scrollbar scrollbar;

static const char *player(int slot) {
    if (slot < 0 || slot >= MAX_CLIENTS || slot == clc.clientNum) return "";
    return Info_ValueForKey(cl.gameState.stringData + cl.gameState.stringOffsets[CS_PLAYERS+slot],"n");
}
static void setTarget(int slot) {
    targetName = player(slot);
    target = targetName.empty() ? -1 : slot;
    chat_playerNum = active == Private ? target : -1;
}
static bool clanEnabled() {
    const char *info = cl.gameState.stringData + cl.gameState.stringOffsets[CS_SERVERINFO];
    return atoi(Info_ValueForKey(info,"sv_stClanChat")) != 0;
}
static void append(Channel channel, const char *text, bool incoming = false) {
    char clean[MAX_STRING_CHARS*3];
    ST_UTF8Sanitize(text,clean,sizeof(clean));
    std::string line(clean);
    const size_t end = line.find_last_not_of("\r\n");
    if (end == std::string::npos) return;
    line.resize(end+1);
    ChannelState &view = channels[channel];
    if (view.history.size() == 128) view.history.pop_front();
    Entry entry;
    entry.id = ++nextId;
    stamp(entry, std::time(nullptr));
    entry.original = std::move(line);
    if(nextTicket) {
        entry.ticket=nextTicket;entry.body=nextBody;entry.language=nextLanguage;entry.source=nextSource;
        nextTicket=0;
    }
    entry.preserveScroll=view.offset>0;
    view.history.push_back(std::move(entry));
    if (incoming) notify(channel, view.history.back().id);
}

static std::string plainNamePrefix(const char *s) {
    std::string result;
    while (*s) {
        if (*s == '^' && s[1] >= '0' && s[1] <= '9') s += 2;
        else if (*s == '\x19') ++s;
        else result += *s++;
    }
    return result;
}
static bool fromLocalPlayer(bool location, Channel channel) {
    const char *slot = Cmd_Argv(location ? 5 : 2);
    if (*slot && strspn(slot, "0123456789") == strlen(slot) && strlen(slot) <= 2 &&
        atoi(slot) < MAX_CLIENTS) return atoi(slot) == clc.clientNum;
    if (clc.clientNum < 0 || clc.clientNum >= MAX_CLIENTS) return false;
    const char *info = cl.gameState.stringData + cl.gameState.stringOffsets[CS_PLAYERS+clc.clientNum];
    std::string name = plainNamePrefix(Info_ValueForKey(info, "n"));
    if (name.empty()) return false;
    if (channel == Team) name = "(" + name + ")";
    if (channel == Private) name = "[" + name + "]";
    const std::string source = plainNamePrefix(Cmd_Argv(1));
    return (location && source == name) || source.compare(0, name.size()+2, name + ": ") == 0;
}
static void submitPublicPreview(const std::string &message) {
    if (CL_TrialsGame() || clc.demoplaying || Cvar_VariableIntegerValue("cg_teamChatsOnly")) return;
    const std::string body = plainNamePrefix(message.c_str());
    if (body.empty()) return;
    append(Public, ("^3[Sending]^7 " + message).c_str());
    auto &entry = channels[Public].history.back();
    entry.pendingBody = body;
    entry.submittedAt = (unsigned)cls.realtime;
    hasPendingPublic = true;
}
static void updatePublicPreviews() {
    if (!hasPendingPublic) return;
    hasPendingPublic = false;
    auto &lines = channels[Public].history;
    for (auto it = lines.begin(); it != lines.end();) {
        if (!it->pendingBody.empty()) {
            unsigned age = (unsigned)cls.realtime - it->submittedAt;
            if (age >= 16000) { it = lines.erase(it); continue; }
            hasPendingPublic = true;
            if (age >= 8000 && !it->echoOverdue) {
                it->echoOverdue = true;
                it->original = "^3[No server echo]^7 " + it->pendingBody;
                it->rows = 0;
            }
        }
        ++it;
    }
}
static void reconcilePublicEcho(bool location) {
    if (!hasPendingPublic) return;
    std::string body = plainNamePrefix(Cmd_Argv(location ? 4 : 1));
    if (!location) {
        const char *info = cl.gameState.stringData + cl.gameState.stringOffsets[CS_PLAYERS+clc.clientNum];
        const std::string prefix = plainNamePrefix(Info_ValueForKey(info,"n")) + ": ";
        if (body.compare(0, prefix.size(), prefix)) return;
        body.erase(0, prefix.size());
    }
    if (body.empty()) return;
    auto &lines = channels[Public].history;
    for (auto it = lines.begin(); it != lines.end(); ++it) {
        if (it->pendingBody == body) { lines.erase(it); return; }
    }
}
static void voice(const char *text) {
    if (cls.state!=CA_ACTIVE || clc.clientNum<0 || clc.clientNum>=MAX_CLIENTS) return;
    const char *info=cl.gameState.stringData+cl.gameState.stringOffsets[CS_PLAYERS+clc.clientNum];
    const std::string own="<"+plainNamePrefix(Info_ValueForKey(info,"n"))+": ";
    append(Team,text,plainNamePrefix(text).compare(0,own.size(),own)!=0);
}
// Called from the cgame's accepted-chat print, after its mute and team filters.
static void printed(const char *text) {
    if (*text != '*' || cls.state != CA_ACTIVE) return;
    const char *cmd = Cmd_Argv(0);
    const bool team = !strcmp(cmd,"tchat") || !strcmp(cmd,"ltchat");
    if (!team && strcmp(cmd,"chat") && strcmp(cmd,"lchat")) return;
    const char *source = Cmd_Argv(1);
    const bool tell = source[0]=='\x19' && source[1]=='[';
    const bool plainTell = text[1]=='[' && strstr(text+1,"^7]: ")!=nullptr;
    const Channel channel = team ? Team : tell || plainTell ? Private : Public;
    bool own = fromLocalPlayer(cmd[0]=='l', channel);
    if (own && channel == Public && !CL_TrialsGame() && clc.clientNum>=0 && clc.clientNum<MAX_CLIENTS)
        reconcilePublicEcho(cmd[0]=='l');
    append(channel, text+1, !own);
}
static void select(Channel channel) {
    scrollbar = {};
    if (active != channel) switchedAt = cls.realtime;
    active = channel;
    chatField = channels[channel].draft;
    chatField.widthInChars = 30;
    chat_team = channel == Team ? qtrue : qfalse;
    chat_playerNum = channel == Private ? target : -1;
    notice.clear();
}

struct Panel {
    float x=10, y, width, height, size, bottom, header, input, content, opacity;
    bool classic;
    float channelWidth, controlsY, controlsH, channelX, inputX, sendX, right;
    int rows;
    Panel() : Panel(Cvar_Get("st_chatSize","100",CVAR_ARCHIVE)->value,
            Cvar_Get("st_chatWidth","42",CVAR_ARCHIVE)->value,Cvar_Get("st_chatHeight","20",CVAR_ARCHIVE)->value,
            Cvar_Get("st_chatOpacity","65",CVAR_ARCHIVE)->value,
            ST_ChatUsesClassic(Cvar_VariableIntegerValue("st_chatAppearance"),Cvar_VariableIntegerValue("st_menuTheme")),
            active,Con_PadKeyboardActive()?262.f:interfacePreview::chatBottom(
                (float)Com_Clampi(190,400,Cvar_VariableIntegerValue("cg_chatBoxHeight")+33),false)) {}
    Panel(float scale,float widthPct,float heightPct,float opacityPct,bool classicLook,Channel page,float anchor)
        : bottom(anchor), opacity(Com_Clamp(0,1,opacityPct*.01f)), classic(classicLook) {
        const auto layout=ST_ChatLayout(scale,widthPct,heightPct,opacityPct);
        size=layout.size;
        if (classic) x=30;
        channelWidth=(classic ? 49.f : 0.f)*size;
        width=std::max(230.0f*size,layout.width);
        height=std::min(bottom-8,std::max(88.f*size,layout.height));
        y=bottom-height;
        header=(classic ? 22.f : 21.f)*size;
        input=(classic ? 24.f : 26.f)*size;
        content=y+header+(page==Private || page==Discord ?(classic?17:18)*size:0);
        channelX=x+8*size;
        right=x+width-8*size;
        controlsY=bottom-input+(classic?1:3)*size;
        controlsH=18*size;
        inputX=channelX+(classic?channelWidth+4*size:0);
        sendX=right-(classic?21:24)*size;
        rows=std::max(1,(int)((bottom-input-content-5*size)/(14*size)));
    }
    // The channel under a point in the row along the top, or -1.
    int channelAt(float px,float py) const {
        if (px<x || px>=x+width || py<y || py>=y+header) return -1;
        return classic ? std::min(Count-1,(int)((px-x)*Count/width)) :
            Com_Clampi(0,Count-1,(int)((px-channelX)*Count/(right-channelX)));
    }
};
static void scroll(int delta) {
    auto &v=channels[active];
    v.offset=Com_Clampi(0,scrollbar.limit,v.offset+delta);
}
static void nextPlayer(int direction) {
    int from=target < 0 ? (direction>0 ? MAX_CLIENTS-1 : 0) : target;
    for(int i=1;i<=MAX_CLIENTS;++i) {
        int slot=(from+i*direction+MAX_CLIENTS)%MAX_CLIENTS;
        if (*player(slot)) {
            if (slot!=target) { Field_Clear(&chatField); Field_Clear(&channels[Private].draft); }
            setTarget(slot); notice.clear(); return;
        }
    }
    setTarget(-1);
}
}

#ifndef ST_CHAT_TEST
#include "cl_social_dm.inc"
#endif
void STChat_Open(int channel,int recipient) {
    using namespace focusChat;
    if (Key_GetCatcher() & KEYCATCH_MESSAGE) {
        Key_SetCatcher(Key_GetCatcher() & ~KEYCATCH_MESSAGE);
        Field_Clear(&chatField); return;
    }
    if (cls.state!=CA_ACTIVE || clc.demoplaying) return;
    for(auto &v:channels) Field_Clear(&v.draft);
    select(channel < 0 ? active : static_cast<Channel>(channel));
    if (channel==Private) setTarget(recipient);
    const Panel p;
    mouseX=p.x+p.width/2;mouseY=p.bottom-p.input/2;
    openedAt=cls.realtime;tabX=-1;
    Key_SetCatcher(Key_GetCatcher() | KEYCATCH_MESSAGE);
    if (Con_AutoKeyboard(false)) Con_SetPadKeyboard(KEYCATCH_MESSAGE);
}
void STChat_Reset() {
    using namespace focusChat;
    hasPendingPublic = false;
    socialDm::dirty=true;channels={};notifications.clear();nextTicket=0;nextBody.clear();select(Public);setTarget(-1);
}
void STChat_PlayerLeft(int slot) {
    using namespace focusChat;
    if(slot==target) {setTarget(-1);Field_Clear(&channels[Private].draft);if(active==Private) Field_Clear(&chatField);}
}
void STChat_Notice(const char *message) {
    if(focusChat::active==focusChat::Clan) focusChat::notice=message;
    focusChat::append(focusChat::Clan,message);
}
static void STChat_TranslationRequested(unsigned ticket,const stTranslationRequest_t *request) {
    using namespace focusChat;
    if(!ticket)return;
    if(CL_TrialsGame()) {
        nextTicket=ticket;nextBody=request->text;nextLanguage=request->target;nextSource=request->source;
    } else {
        for(auto &channel:channels) {
            if(channel.history.empty())continue;
            auto &e=channel.history.back();
            if(e.ticket || !e.pendingBody.empty() || e.original.size()<strlen(request->text) ||
               e.original.compare(e.original.size()-strlen(request->text),strlen(request->text),request->text)!=0)continue;
            e.ticket=ticket;e.body=request->text;e.language=request->target;e.source=request->source;break;
        }
    }
}
static void STChat_TranslationReady(const stTranslationResult_t *result) {
    using namespace focusChat;
    for(auto &channel:channels)for(auto &e:channel.history)if(e.ticket==result->ticket) {
        e.ticket=0;
        if(e.language==result->target && e.original.size()>=e.body.size() &&
           e.original.compare(e.original.size()-e.body.size(),e.body.size(),e.body)==0)
            e.translated=std::string("^5[")+ST_LanguageTag(e.language)+"] ^7"+
                e.original.substr(0,e.original.size()-e.body.size())+result->text;
        return;
    }
}
void STChat_ClanMessage(int slot,const char *message) {
    using namespace focusChat;
    const char *info=cl.gameState.stringData+cl.gameState.stringOffsets[CS_PLAYERS+slot];
    std::string line=std::string(Info_ValueForKey(info,"n"))+"^7: ^8"+message;
    append(Clan,line.c_str(),slot!=clc.clientNum);
}
void STChat_Mouse(int dx,int dy) {
    using namespace focusChat;
    mouseX=Com_Clamp(0,639,mouseX+dx*640.f/std::max(1,cls.glconfig.vidWidth));
    mouseY=Com_Clamp(0,479,mouseY+dy*480.f/std::max(1,cls.glconfig.vidHeight));
    if (!Key_IsDown(A_MOUSE1)) scrollbar.grab=-1;
    if (scrollbar.grab>=0 && scrollbar.limit>0 && scrollbar.span>scrollbar.thumb) {
        const float pos=Com_Clamp(0,1,(mouseY-scrollbar.grab-scrollbar.top)/(scrollbar.span-scrollbar.thumb));
        channels[active].offset=(int)((1-pos)*scrollbar.limit+.5f);
    }
}
bool STChat_IsCycleKey(int key) {
    return key==Cvar_Get("st_chatCycleKey",va("%d",A_TAB),CVAR_ARCHIVE)->integer ||
           key==Cvar_Get("st_chatCycleAlt","-1",CVAR_ARCHIVE)->integer;
}
bool STChat_Key(int key) {
    using namespace focusChat;
    const Panel p;
    int destination=-1;
    if (STChat_IsCycleKey(key)) destination=(active+(Key_IsDown(A_SHIFT)?Count-1:1))%Count;
    else if(key==A_MOUSE1 && !Con_PadKeyboardActive()) {
        scrollbar.grab=-1;
        if (mouseX>=p.x && mouseX<p.x+p.width && mouseY>=p.y && mouseY<p.bottom) {
            if (mouseY>=p.controlsY && mouseY<p.controlsY+p.controlsH) {
                if (p.classic && mouseX>=p.channelX && mouseX<p.channelX+p.channelWidth)
                    destination=(active+(Key_IsDown(A_SHIFT)?Count-1:1))%Count;
                else if (mouseX>=p.sendX && mouseX<p.right && *chatField.buffer)
                    STChat_FinishInput();
            } else if (mouseY<p.y+p.header) destination=p.channelAt(mouseX,mouseY);
            else if (mouseY>=p.y+p.header && mouseY<p.content) {
                if (active==Discord) socialDm::activate(mouseX<p.x+p.width/2?-1:1);
                if (active==Private) nextPlayer(mouseX<p.x+p.width/2?-1:1);
            } else if (scrollbar.limit && mouseX>=p.right-5*p.size && mouseX<p.right+4*p.size &&
                       mouseY>=scrollbar.top && mouseY<scrollbar.top+scrollbar.span) {
                const float thumbY=scrollbar.thumbTop(channels[active].offset);
                if (mouseY<thumbY) scroll(p.rows);
                else if(mouseY>=thumbY+scrollbar.thumb) scroll(-p.rows);
                else scrollbar.grab=mouseY-thumbY;
            }
        }
        if(destination<0) return true;
    } else if (key==A_MWHEELUP || key==A_MWHEELDOWN || key==A_PAGE_UP || key==A_PAGE_DOWN) {
        int step=key==A_PAGE_UP||key==A_PAGE_DOWN?p.rows:1;
        scroll(key==A_MWHEELUP||key==A_PAGE_UP?step:-step);return true;
    } else if(active==Discord && (key==A_CURSOR_UP || key==A_CURSOR_DOWN)) {
        socialDm::activate(key==A_CURSOR_DOWN?1:-1);return true;
    } else if(active==Private && (key==A_CURSOR_UP || key==A_CURSOR_DOWN)) {
        nextPlayer(key==A_CURSOR_DOWN?1:-1);return true;
    }
    if(destination<0) return false;
    channels[active].draft=chatField;select((Channel)destination);return true;
}
bool STChat_Send() {
    using namespace focusChat;
    if(active==Discord && cls.state==CA_ACTIVE) {
        if(*chatField.buffer)socialDm::submit();else if(!socialDm::ready || !socialDm::selected)socialDm::activate(1);
        else return true;
        return false;
    }
    if(!*chatField.buffer || cls.state!=CA_ACTIVE)return true;
    char command[MAX_STRING_CHARS];
    if(active==Private && (target<0 || targetName!=player(target))) {
        setTarget(-1);notice="Select a player before sending.";return false;
    }
    if(active==Team) {
        const char *info=cl.gameState.stringData+cl.gameState.stringOffsets[CS_SERVERINFO];
        if(atoi(Info_ValueForKey(info,"g_gametype"))<GT_TEAM) {
            notice="Team chat requires a team match.";return false;
        }
    }
    if(active==Clan && !clanEnabled()){notice="Clan chat is disabled on this server.";return false;}
    std::string message=chatField.buffer;
    for(char &c:message){if(c=='"') c='\'';else if((unsigned char)c<32)c=' ';}
    if(active==Clan) message=ST_ChatColorized(message.c_str());
    if(active==Private) Com_sprintf(command,sizeof(command),"tell %d \"%s\"",target,message.c_str());
    else Com_sprintf(command,sizeof(command),"%s \"%s\"",active==Clan?"say_clan":active==Team?"say_team":"say",message.c_str());
    CL_AddReliableCommand(command,qfalse);
    if (active == Public) submitPublicPreview(message);
    return true;
}
void STChat_FinishInput() {
    const bool hasText = *chatField.buffer != 0;
    if (!STChat_Send()) return;
    Field_Clear(&chatField);
    chatField.widthInChars = 30;
    auto &view = focusChat::channels[focusChat::active];
    view.draft = chatField;
    view.offset = 0;
    focusChat::notice.clear();
    if (!hasText) Key_SetCatcher(Key_GetCatcher() & ~KEYCATCH_MESSAGE);
}

namespace focusChat {
static const vec4_t channelInk[Count]={{.31f,1,.38f,1},{.18f,.94f,1,1},{1,.56f,.84f,1},{1,.61f,.18f,1},{1,1,1,1}};
static const vec4_t discordInk={.62f,.68f,1,1};
static const float *accentInk(int channel,bool classic) { return channel==Discord && !classic ? discordInk : channelInk[channel]; }

static qboolean layoutText(const Panel& panel,stChatLayoutRequest_t& request,
                           stChatLayoutResult_t& result,bool measureOnly=false) {
#ifdef ST_CHAT_TEST
    return STCT_Layout(&request,&result);
#else
    return STCT_LayoutStyle(&request,&result,!panel.classic,measureOnly && !panel.classic);
#endif
}

static void drawFeed(const Panel &p, const std::deque<Notification> &items, const std::array<ChannelState,Count> &pages,
                     int duration,unsigned now,bool example) {
    const float s = p.size, row = 13*s, left = p.x+2*s;
    float labelWidth = 0;
    std::array<std::string,Count> tags;
    for (int i=0; i<Count; ++i) {
        if (p.classic) tags[i] = "[" + std::string(STML_Translate(labels[i])) + "]";
        else tags[i] = labels[i];
        labelWidth = std::max(labelWidth, p.classic ? CL_PersonalText(tags[i].c_str(),.61f*s,0,0,nullptr,false) :
            glass::width(labels[i],.56f*s)+4*s);
    }
    labelWidth = std::min(labelWidth+5*s, p.width*.32f);
    const float bodyX = left+labelWidth, width = p.width-labelWidth-6*s;
    int available = std::max(1,std::min(6,static_cast<int>(p.height/row)));
    float y = p.bottom;
    const float fadeTime = std::min(3500.f, duration*.4f);
    int slot = 24;
    for (auto it=items.rbegin(); it!=items.rend() && available; ++it) {
        if (now-it->arrived>=static_cast<unsigned>(duration)) continue;
        std::string line;
        int language = 0;
        if (it->channel == Discord) line = it->discordText;
        else {
            if (!example && !CL_TrialsGame() && !foreignChat::enabled()) continue;
            const auto &history = pages[it->channel].history;
            auto e = std::find_if(history.rbegin(),history.rend(),[&](const Entry &v){return v.id == it->id;});
            if (e == history.rend()) continue;
            line = e->original;
            if (!e->translated.empty() && Cvar_VariableIntegerValue("st_translate") &&
                e->language == Cvar_VariableIntegerValue("st_translateTarget") && e->source == Cvar_VariableIntegerValue("st_translateSource")) {
                line = Cvar_VariableIntegerValue("st_translateOriginal") ? line+"\n"+e->translated : e->translated;
                language = e->language;
            }
        }
        stChatLayoutRequest_t request={slot,line.c_str(),width,10*s,row,language};
        stChatLayoutResult_t result={};
        const bool shaped = layoutText(p,request,result)!=0;
        const int count = shaped ? std::min(available,std::min(2,std::max(1,result.lines))) : 1;
        const float alpha = std::min(1.f,(duration-static_cast<int>(now-it->arrived))/fadeTime);
        const float *ink = accentInk(it->channel,p.classic);
        vec4_t label={ink[0],ink[1],ink[2],alpha}, white={1,1,1,alpha};
        vec4_t shade={.012f,.025f,.038f,alpha*p.opacity};
        y -= count*row;
        const char *tag = tags[it->channel].c_str();
        if (!p.classic) {
            // Each line slides in on its own glass, which clears towards the right.
            const float in=example ? 1.f : glass::easeOut(glass::since(static_cast<int>(it->arrived),0,180)), h=count*row-s;
            SCR_FillRect(left-2*s,y,p.width*.45f*in,h,shade);
            glass::fade(left-2*s+p.width*.45f*in,y,p.width*.55f*in,h,shade,1);
            glass::fade(left-2*s,y,p.width*.4f*in,h,ink,alpha*.16f);
            glass::fill(left-2*s,y,1.3f*s,h,ink,alpha*.95f);
            const float size=glass::fit(tag,.56f*s,labelWidth-4*s);
            glass::words(tag,size,left+3*s,y+6*s-9.5f*size,ink,alpha);
        } else {
            const float size=.61f*s, tw=CL_PersonalText(tag,size,0,0,nullptr,false);
            CL_PersonalText(tag,size*std::min(1.f,(labelWidth-3*s)/std::max(1.f,tw)),left,y+s,label,false);
        }
        if (shaped) STCT_DrawAlpha(slot,bodyX,y,0,count,alpha);
        else re->Font_DrawString(bodyX,y,line.c_str(),white,cls.menuFont,static_cast<int>(width),.35f*s);
        available -= count;
        --slot;
    }
}
static void drawNotifications() {
    const int duration=Cvar_VariableIntegerValue("cg_chatBox");
    const unsigned now=static_cast<unsigned>(cls.realtime);
    while (!notifications.empty() && (duration<=0 || now-notifications.front().arrived>=static_cast<unsigned>(duration)))
        notifications.pop_front();
    if (!notifications.empty() && !foreignChat::hidden && Cvar_VariableIntegerValue("cg_draw2D") &&
        !Cvar_VariableIntegerValue("st_photoMode"))
        drawFeed(Panel(),notifications,channels,duration,now,false);
}
}
static void STChat_DrawPanel(const focusChat::Panel &p,focusChat::Channel active,focusChat::ChannelState &v,
                             focusChat::Scrollbar &scrollbar,const field_t &inputField,std::string &panelNotice,
                             const std::string &recipientName,std::string prefix,bool example) {
    using namespace focusChat;
    const auto caption=[&p](const char *label,float scale,float x,float y,const float *color,bool centered) {
        if(!p.classic) {
            const float size=scale*1.02f;
            return color ? glass::words(label,size,x,y+1.5f*p.size,color,color[3],centered?1:0) : glass::width(label,size);
        }
        const char *localized=STML_Translate(label);
        for(const char *c=localized;*c;++c)
            if((unsigned char)*c>=128)return CL_PersonalText(label,scale,x,y,color,centered);
        const int font=re->RegisterFont("ergoec");
        const float width=re->Font_StrLenPixels(localized,font,scale);
        if(color)re->Font_DrawString(centered?x-width/2:x,y,localized,color,font,-1,scale);
        return width;
    };
    const vec4_t text={.88f,.95f,1,1}, muted={.61f,.76f,.83f,1},gold={1,.76f,.31f,1};
    const float s=p.size, tab=p.width/Count;
    const float *accent=accentInk(active,p.classic);
    if (!p.classic) {
        // Dark glass under a row of channels. The blade slides to the one in use.
        const float in=example ? 1.f : glass::easeOut(glass::since(openedAt,0,200));
        const float shown=std::min(1.f,p.opacity+.10f);
        glass::fill(p.x,p.y,p.width,p.height,glass::ink,shown*in);
        glass::fill(p.x,p.y,p.width,p.header,glass::panel,.55f*in);
        glass::fade(p.x,p.y+p.header,p.width*.6f,p.height-p.header-p.input,accent,.05f*in);
        glass::fill(p.x,p.y+p.header-.4f,p.width,.8f,glass::cyan,.20f*in);
        const float room=(p.right-p.channelX)/Count;
        for (int i=0;i<Count;++i) {
            const char *label=i==Discord && !example && socialDm::hasUnread() ? "Discord *" : labels[i];
            const bool over=!example && i!=active && p.channelAt(mouseX,mouseY)==i;
            const float size=glass::fit(label,.62f*s,room-5*s);
            const float *ink=i==active?accent:over?glass::text:glass::muted;
            if (over) glass::fill(p.channelX+i*room,p.y,room,p.header,glass::cyan,.09f);
            glass::words(label,size,p.channelX+(i+.5f)*room,p.y+p.header/2-9.5f*size,ink,in,1);
        }
        const float want=p.channelX+active*room;
        static int moved;
        const float step=Com_Clamp(0,1,(cls.realtime-moved)/70.f);
        moved=cls.realtime;
        float at=want;
        if (!example) {
            tabX=tabX<0 || !glass::motion() || std::fabs(want-tabX)<.3f ? want : tabX+(want-tabX)*step;
            at=tabX;
        }
        glass::blade(at+3*s,p.y+p.header-.4f,room-6*s,accent,in,1,1.3f*s);
    }
    if (p.classic) {
        const float opacity=p.opacity;
        const vec4_t navy={.025f,.045f,.18f,opacity}, bar={.24f,.25f,.53f,opacity};
        SCR_FillRect(p.x,p.y,p.width,p.height,navy);
        SCR_FillRect(p.x,p.y,p.width,p.header,bar);
        SCR_FillRect(p.x,p.bottom-p.input,p.width,p.input,bar);
    }
    for(int i=0;p.classic && i<Count;++i) {
        caption(i==Discord && !example && socialDm::hasUnread()?"Discord *":labels[i],.55f*s,p.x+(i+.5f)*tab,p.y+(p.classic?5:8)*s,i==active?gold:p.classic?text:muted,true);
        if(i==active) SCR_FillRect(p.x+i*tab+4*s,p.y+p.header-2*s,tab-8*s,s,gold);
    }
    float left=p.channelX;
    if(active==Discord) {
        std::string label=example?"Conversation":socialDm::heading();
        float scale=.53f*s, w=caption(label.c_str(),scale,0,0,nullptr,false);
        if(w>p.width-18*s)scale*=(p.width-18*s)/w;
        if(!p.classic) {
            glass::chevron(p.channelX+6*s,p.y+p.header+9*s,9*s,false,glass::muted,1);
            glass::chevron(p.right-6*s,p.y+p.header+9*s,9*s,true,glass::muted,1);
        }
        caption(label.c_str(),scale,p.x+p.width/2,p.y+p.header+(p.classic?0:3)*s,p.classic?gold:text,true);
    }
    if(active==Private) {
        const std::string name=recipientName.empty()?std::string("Select a player"):recipientName;
        std::string recipient=p.classic?"<   "+name+"^7   >":name;
        if(!p.classic) {
            glass::chevron(p.channelX+6*s,p.y+p.header+9*s,9*s,false,accent,1);
            glass::chevron(p.right-6*s,p.y+p.header+9*s,9*s,true,accent,1);
        }
        float scale=.53f*s, w=caption(recipient.c_str(),scale,0,0,nullptr,false);
        if(w>p.width-18*s)scale*=(p.width-18*s)/w;
        caption(recipient.c_str(),scale,p.x+p.width/2,p.y+p.header+(p.classic?0:3)*s,text,true);
    }
    if(!example && active==Discord && socialDm::ready) {
        socialDm::sync();
        if(socialDm::selected)panelNotice=socialDm::status;
    }
    const float inputY=p.bottom-p.input, row=14*s, stampWidth=32*s;
    const float messageX=left+stampWidth;
    const float wrapWidth=p.right-8*s-messageX;
    const bool translate=Cvar_VariableIntegerValue("st_translate")!=0;
    const int language=Cvar_VariableIntegerValue("st_translateTarget"), source=Cvar_VariableIntegerValue("st_translateSource");
    const bool both=Cvar_VariableIntegerValue("st_translateOriginal")!=0;
    auto shown=[&](const Entry &e) {
        if(!e.showingTranslation)return e.original;
        return both ? e.original+"\n"+e.translated : e.translated;
    };
    int total=0;
    for(auto &e:v.history) {
        bool translated=translate && e.language==language && e.source==source && !e.translated.empty();
        if(!e.rows || e.lastWidth!=wrapWidth || e.lastScale!=s || e.showingTranslation!=translated || e.showingBoth!=both) {
            e.showingTranslation=translated;e.showingBoth=both;e.lastWidth=wrapWidth;e.lastScale=s;
            const std::string str=shown(e);
            stChatLayoutRequest_t measure={28,str.c_str(),wrapWidth,10*s,row,translated?language:0};
            stChatLayoutResult_t measured={};e.rows=layoutText(p,measure,measured,true)?std::max(1,measured.lines):1;
        }
        if(e.preserveScroll && v.offset>0)v.offset+=e.rows;
        e.preserveScroll=false;
        total+=e.rows;
    }
    const int historyRows=std::max(0,p.rows-(panelNotice.empty()?0:1));
    const int maxScroll=std::max(0,total-historyRows);
    v.offset=Com_Clampi(0,maxScroll,v.offset);
    int skip=v.offset, remaining=historyRows, slot=0;
    float y=inputY-2*s;
    for(auto it=v.history.rbegin();it!=v.history.rend() && remaining>0;++it) {
        if(skip>=it->rows){skip-=it->rows;continue;}
        int count=std::min(remaining,it->rows-skip), first=it->rows-skip-count;
        const std::string str=shown(*it);
        stChatLayoutRequest_t request={slot,str.c_str(),wrapWidth,10*s,row,it->showingTranslation?language:0};
        stChatLayoutResult_t result={};
        y-=count*row;
        if(first==0) {
            float scale=.60f*s;
            const float w=caption(it->stamp,scale,0,0,nullptr,false);
            if(w>stampWidth-3*s)scale*=(stampWidth-3*s)/w;
            if(p.classic) caption(it->stamp,scale,left,y+1.5f*s,muted,false);
            else glass::words(it->stamp,glass::fit(it->stamp,.50f*s,stampWidth-4*s),left,y+2.1f*s,muted,.8f);
        }
        if(layoutText(p,request,result))STCT_Draw(slot,messageX,y,first,count);
        else re->Font_DrawString(messageX,y,str.c_str(),text,cls.menuFont,wrapWidth,.35f*s);
        remaining-=count;skip=0;slot=(slot+1)%25;
    }
    if(v.history.empty() || !panelNotice.empty()) {
        const char *hint=!panelNotice.empty()?panelNotice.c_str():active==Discord?(socialDm::ready?"Select a conversation to read its messages.":"Optional one-to-one messages with Discord friends."):active==Clan&&!clanEnabled()?"Clan chat is disabled on this server.":"No messages yet.";
        float scale=.48f*s, width=caption(hint,scale,0,0,nullptr,false);
        if(width>wrapWidth)scale*=wrapWidth/width;
        caption(hint,scale,left,p.content+2*s,muted,false);
    }
    scrollbar.limit=maxScroll;
    scrollbar.top=p.content+2*s;
    scrollbar.span=inputY-2*s-scrollbar.top;
    scrollbar.thumb=maxScroll ? std::min(scrollbar.span,std::max(6*s,scrollbar.span*historyRows/(float)total)) : scrollbar.span;
    const vec4_t track={.19f,.42f,.51f,.46f};
    if(p.classic) SCR_FillRect(p.right-s,scrollbar.top,1.5f*s,scrollbar.span,track);
    else if(maxScroll>0) glass::fill(p.right-.9f*s,scrollbar.top,1.1f*s,scrollbar.span,glass::cyan,.16f);
    if(maxScroll>0) {
        if(p.classic) SCR_FillRect(p.right-1.75f*s,scrollbar.thumbTop(v.offset),3*s,scrollbar.thumb,text);
        else glass::fill(p.right-1.5f*s,scrollbar.thumbTop(v.offset),2.4f*s,scrollbar.thumb,glass::cyan,
            !example && (scrollbar.grab>=0 || mouseX>=p.right-5*s && mouseX<p.right+4*s && mouseY>=scrollbar.top && mouseY<inputY) ? .95f : .62f);
    }
    else scrollbar.grab=-1;

    const bool onControls=!example && mouseY>=p.controlsY && mouseY<p.controlsY+p.controlsH;
    const bool onSend=onControls && mouseX>=p.sendX && mouseX<p.right;
    auto icon=[&](const char *name,float x,const float *tint) {
        const float h=12*s;
        const float w=h*(cls.glconfig.vidHeight/480.f)/(std::max(1,cls.glconfig.vidWidth)/640.f);
        foreignChat::picture(x-w/2,p.controlsY+(p.controlsH-h)/2,w,h,0,0,1,1,CL_PersonalArt(name),tint);
    };
    if(!p.classic) {
        // The line being typed rests on a blade in the channel's own color.
        const bool ready=*inputField.buffer!=0;
        glass::fill(p.inputX,p.controlsY,p.right-p.inputX,p.controlsH,glass::panel,.80f);
        glass::blade(p.inputX,p.controlsY+p.controlsH,p.right-p.inputX,accent,1,ready?.95f:.45f,1.1f*s);
        if(ready) glass::button(p.sendX,p.controlsY+1.5f*s,p.right-p.sendX-1.5f*s,p.controlsH-3*s,gold,onSend?1.f:.86f,1);
        glass::plane((p.sendX+p.right-1.5f*s)/2,p.controlsY+p.controlsH/2,11*s,ready?glass::ink:glass::muted,ready?1.f:.65f);
    } else {
    const char *channelLabel=active==Discord && !example && socialDm::hasUnread() ? "Discord *" : labels[active];
    const float labelX=p.channelX;
    float labelScale=.55f*s;
    const float room=p.channelX+p.channelWidth-3*s-labelX;
    const float labelWidth=caption(channelLabel,labelScale,0,0,nullptr,false);
    if(labelWidth>room)labelScale*=room/labelWidth;
    caption(channelLabel,labelScale,labelX+room/2,p.controlsY+3*s,text,true);
    icon("chat_send",(p.sendX+p.right)/2,!*inputField.buffer?muted:onSend?text:gold);
    }
    left=p.inputX+4*s;
    if(prefix.empty())prefix=colors[active];
    const std::string input=prefix+std::string(inputField.buffer,inputField.cursor)+
        (((cls.realtime>>8)&1)?"":"|")+(inputField.buffer+inputField.cursor);
    stChatLayoutRequest_t request={30,input.c_str(),p.sendX-left-2*s,11*s,16*s,0};
    stChatLayoutResult_t result={};
    if(!*inputField.buffer) {
        float scale=.5f*s;
        // The new box names who will read the message before it is written.
        static const char *const readers[Count]={"Message everyone...","Message your team...","Message this player...","Message your clan...","Message on Discord..."};
        const char *placeholder=p.classic?"Type a message...":active==Private && recipientName.empty()?"Choose a player with the arrows...":readers[active];
        const float w=caption(placeholder,scale,0,0,nullptr,false);
        if(w>request.width)scale*=request.width/w;
        caption(placeholder,scale,left,p.controlsY+(p.classic?3.f:2.6f)*s,muted,false);
    } else if(layoutText(p,request,result)){
        std::string before=prefix+std::string(inputField.buffer,inputField.cursor)+"|";
        stChatLayoutRequest_t caret={29,before.c_str(),request.width,request.fontSize,request.lineHeight,0};
        stChatLayoutResult_t position={};
        layoutText(p,caret,position,true);
        STCT_Draw(30,left,p.controlsY+2*s,Com_Clampi(0,result.lines-1,position.lines-1),1);
    } else re->Font_DrawString(left,p.controlsY+2*s,input.c_str(),text,cls.menuFont,(int)request.width,.4f*s);
    if(!example && !Con_PadKeyboardActive()) {
        if(p.classic)CL_PersonalPic("classic_cursor",mouseX,mouseY,40,40);
        else CL_PersonalPic("cursor",mouseX-1,mouseY-1,12,14);
    }
}
void STChat_Draw() {
    using namespace focusChat;
    if(cls.state!=CA_ACTIVE)return;
    updatePublicPreviews();
    if(Key_GetCatcher()!=KEYCATCH_MESSAGE){
        if(!Key_GetCatcher()) drawNotifications();
        return;
    }
    STChat_DrawPanel(Panel(),active,channels[active],scrollbar,chatField,notice,targetName,ST_ChatColorPrefix(),false);
}
void STChat_DefaultKeys() {
    Cvar_Get("cl_stChannelFeed","1",CVAR_ROM);
    Cvar_Get("st_chatAppearance","0",CVAR_ARCHIVE);
    Cvar_Get("st_chatCycleKey",va("%d",A_TAB),CVAR_ARCHIVE);
    Cvar_Get("st_chatCycleAlt","-1",CVAR_ARCHIVE);
    if(Cvar_Get("st_chatKeysUpdated","0",CVAR_ARCHIVE)->integer)return;
    const char *old=Key_GetBinding(A_ENTER);
    if(!old || !*old || !Q_stricmp(old,"+use")) {
        if(old && *old && Key_GetKey("+use")==A_ENTER) {
            const char *alternate=Key_GetBinding(A_KP_ENTER);
            if(!alternate || !*alternate)Key_SetBinding(A_KP_ENTER,"+use");
        }
        Key_SetBinding(A_ENTER,"messagemode");
    }
    Cvar_Set("st_chatKeysUpdated","1");
}
