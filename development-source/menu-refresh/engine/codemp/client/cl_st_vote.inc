// A vote opens in front of the player: what it is about, then Aurebesh letters
// that turn into the question, then Yes and No. Movement keys keep working.
// Once answered, or put aside, a small count stays at the top left.
#include "cl_st_vote.h"
namespace votePrompt {
using namespace glass;
static constexpr int length=30000, settle=700;
static const vec4_t yesInk={.30f,1,.52f,1}, noInk={1,.36f,.36f,1};
static const char question[]="Vote: Yes or No?";

static struct {
    int time=0, opened=0, closed=0, away=0, calledAt=-100000, answeredAt=0;
    int yes=0, no=0, answer=0;              // answer: 1 yes, -1 no
    bool aside=false, mine=false;
    float x=320, y=284;
    std::string subject;
} vote;

static const char *config(int index) { return cl.gameState.stringData+cl.gameState.stringOffsets[index]; }
static bool refreshed() { return Cvar_VariableIntegerValue("st_menuTheme")!=0; }
static bool eligible() {
    if (clc.demoplaying || clc.clientNum<0 || clc.clientNum>=MAX_CLIENTS) return false;
    const int mode=atoi(Info_ValueForKey(config(CS_SERVERINFO),"g_gametype"));
    // Duel queues vote too; elsewhere the server turns spectators away.
    return mode==GT_DUEL || mode==GT_POWERDUEL ||
        atoi(Info_ValueForKey(config(CS_PLAYERS+clc.clientNum),"t"))!=TEAM_SPECTATOR;
}
static bool begins(const std::string &s,const char *head) { return !Q_stricmpn(s.c_str(),head,strlen(head)); }
static std::string tail(const std::string &s,size_t n) {
    std::string rest=s.size()>n?s.substr(n):"";
    rest.erase(std::remove(rest.begin(),rest.end(),'"'),rest.end());
    const size_t first=rest.find_first_not_of(" :");
    return first==std::string::npos?"":rest.substr(first);
}
// What is being decided, in plain words. Server mods with their own votes
// already send a readable line, which is shown as it is.
static std::string readable(const std::string &raw) {
    if (begins(raw,"map_restart")) return "Restart the map";
    if (begins(raw,"vstr nextmap") || begins(raw,"nextmap")) return "Go to the next map";
    if (begins(raw,"map ")) return "Change the map to "+tail(raw,4);
    if (begins(raw,"g_gametype")) return "Change the game type to "+tail(raw,10);
    if (begins(raw,"game type:")) return "Change the game type to "+tail(raw,10);
    if (begins(raw,"force mode:")) return "Change the force mode to "+tail(raw,11);
    if (begins(raw,"g_dowarmup")) return atoi(tail(raw,10).c_str())?"Turn warmup on":"Turn warmup off";
    if (begins(raw,"kick ")) return "Kick "+tail(raw,5);
    if (begins(raw,"clientkick ")) return "Kick player "+tail(raw,11);
    if (begins(raw,"timelimit ")) return "Set the time limit to "+tail(raw,10)+" minutes";
    if (begins(raw,"fraglimit ")) return "Set the score limit to "+tail(raw,10);
    return raw.empty()?"A vote was called":raw;
}
static void sound(const char *name) {
    const std::string path=std::string("sound/st_ui/")+name+".wav";
    const sfxHandle_t handle=FS_ReadFile(path.c_str(),nullptr)>0?S_RegisterSound(path.c_str()):S_RegisterSound("sound/player/talk.wav");
    if (handle) S_StartLocalSound(handle,CHAN_LOCAL_SOUND);
}
static bool running() { return vote.time!=0; }
static bool asking() { return running() && !vote.answer && eligible(); }
static bool card() { return asking() && !vote.aside && !Cvar_VariableIntegerValue("st_controllerActive"); }
static bool listening() {
    return refreshed() && cls.state==CA_ACTIVE && asking() && !Key_GetCatcher() &&
        Cvar_VariableIntegerValue("cg_draw2D") && !Cvar_VariableIntegerValue("st_photoMode");
}

struct Box { float x,y,w,h; bool has(float px,float py) const { return px>=x && px<x+w && py>=y && py<y+h; } };
static constexpr Box frame={165,142,310,132}, yesBox={185,212,133,27}, noBox={322,212,133,27};

static void put(bool yes) {
    vote.answer=yes?1:-1;
    vote.answeredAt=vote.away=cls.realtime;
    CL_AddReliableCommand(yes?"vote yes":"vote no",qfalse);
    sound("confirm");
}
static void sync() {
    const int time=refreshed()?atoi(config(CS_VOTE_TIME)):0;
    if (time!=vote.time) {
        const bool before=running();
        vote.time=time;
        if (time) {
            vote.opened=cls.realtime;vote.closed=0;vote.away=0;vote.answer=0;vote.aside=false;
            vote.x=320;vote.y=261; // On the card, just clear of both answers.
            // The server counts whoever calls a vote as a yes.
            vote.mine=cls.realtime-vote.calledAt<4000;
            if (vote.mine) { vote.answer=1;vote.answeredAt=vote.away=cls.realtime; }
            vote.calledAt=-100000;
            sound("open");
        } else if (before) vote.closed=cls.realtime;
    }
    if (time) {
        char clean[MAX_STRING_CHARS*3];
        ST_UTF8Sanitize(config(CS_VOTE_STRING),clean,sizeof(clean));
        vote.subject=readable(clean);
        vote.yes=atoi(config(CS_VOTE_YES));vote.no=atoi(config(CS_VOTE_NO));
    }
}

// Each letter lands in Aurebesh, holds while the line can be read, then turns
// over into its Latin letter from left to right.
static void headline(float cx,float y,float scale,float alpha) {
    const char *shown=STML_Translate(question);
    if (!plain(shown)) { words(shown,scale,cx,y,text,alpha*since(vote.opened,150,300),1); return; }
    const int count=(int)strlen(shown);
    const float total=width(shown,scale), pitch=15.5f*scale*aspect();
    float latin=cx-total/2;
    const int yesAt=(int)(strstr(shown,"Yes")?strstr(shown,"Yes")-shown:-10), noAt=(int)(strstr(shown,"No?")?strstr(shown,"No?")-shown:-10);
    for (int i=0;i<count;++i) {
        const char c=shown[i];
        const float step=advance(c)*scale;
        const float land=easeOut(since(vote.opened,140+i*38,200)), turn=since(vote.opened,1050+i*55,260);
        const float *ink=i>=yesAt && i<yesAt+3?yesInk:i>=noAt && i<noAt+2?noInk:text;
        const float ax=cx+(i-(count-1)*.5f)*pitch, lx=latin+step/2, x=ax+(lx-ax)*easeOut(turn);
        const float cap=y+9.5f*scale;
        if (turn<.5f && c!=' ') {
            const float fold=1-turn*2;
            aurebesh(c,x,cap-(1-land)*9*scale,23*scale*(1.5f-.5f*land),cyan,alpha*land,fold);
        }
        if (turn>0 && c!=' ') {
            const float open=Com_Clamp(0,1,turn*2-1), flash=1-std::fabs(turn*2-1);
            glow(x,cap,15*scale,cyan,alpha*.55f*flash);
            vec4_t color;mix(cyan,ink,open,color);
            if (open>0) letter(c,x-step/2*open,y,scale,color,alpha*open,open);
        }
        latin+=step;
    }
}
static void choice(const Box &b,const char *key,const char *label,int count,const float *color,float alpha) {
    const bool over=b.has(vote.x,vote.y) && !Key_GetCatcher();
    button(b.x,b.y,b.w,b.h,color,alpha*(over?.34f:.12f),alpha*(over?1.f:.55f));
    if (over) blade(b.x+6,b.y+b.h-.6f,b.w-12,color,1,alpha,1.1f);
    const float cy=b.y+b.h/2, kw=15*aspect();
    fill(b.x+11,cy-7.5f,kw,15,color,alpha*.22f);
    words(key,.62f,b.x+11+kw/2,cy-5.9f,text,alpha,1);
    words(label,.84f,b.x+11+kw+9,cy-8.f,text,alpha);
    words(va("%d",count),.72f,b.x+b.w-13,cy-6.8f,color,alpha,2);
}
static float remaining() { return Com_Clamp(0,1,1-(cl.serverTime-vote.time)/(float)length); }
static void drawCard(float alpha) {
    const float in=easeOut(since(vote.opened,0,220)), a=alpha*in;
    const Box f=frame;
    fill(f.x,f.y,f.w,f.h,ink,.86f*a);
    fill(f.x,f.y,f.w,f.h,panel,.35f*a);
    fade(f.x,f.y,f.w*.7f,f.h,cyan,.07f*a);
    blade(f.x,f.y,f.w,cyan,easeOut(since(vote.opened,40,340)),a,1.5f);
    words(vote.subject.c_str(),fit(vote.subject.c_str(),.86f,f.w-28),f.x+f.w/2,f.y+11,gold,a*since(vote.opened,80,220),1);
    headline(f.x+f.w/2,f.y+36,1.34f,alpha);
    const float buttons=a*since(vote.opened,260,260);
    choice(yesBox,"Y","Yes",vote.yes,yesInk,buttons);
    choice(noBox,"N","No",vote.no,noInk,buttons);
    words("Press Y or N, or click. Right click gives your mouse back.",.50f,f.x+f.w/2,f.y+107,muted,buttons,1);
    fill(f.x,f.y+f.h-1.6f,f.w,1.6f,cyan,.14f*a);
    fill(f.x,f.y+f.h-1.6f,f.w*remaining(),1.6f,cyan,.85f*a);
}
static void drawCount(float alpha) {
    const float a=alpha*easeOut(since(std::max(vote.opened,vote.away),0,260));
    const float x=8, y=56, h=31, size=fit(vote.subject.c_str(),.62f,230);
    const int seconds=std::max(0,(length-(cl.serverTime-vote.time))/1000);
    const char *note=!running()?"Vote closed":vote.mine?"You called this vote":vote.answer>0?"You voted Yes":vote.answer<0?"You voted No":
        !eligible()?"Vote in progress":Cvar_VariableIntegerValue("st_controllerActive")?"Pause, then Vote":"Press Y or N";
    const float w=std::max(150.f,std::max(width(vote.subject.c_str(),size),width(note,.50f)+96)+20);
    fill(x,y,w,h,ink,.62f*a);
    blade(x,y,w,cyan,easeOut(since(std::max(vote.opened,vote.away),0,320)),a,1.1f);
    words(vote.subject.c_str(),size,x+8,y+5,text,a);
    float at=x+8;
    at+=words(note,.50f,at,y+19,vote.answer>0?yesInk:vote.answer<0?noInk:asking()?gold:muted,a)+10;
    at+=words(va("Yes %d",vote.yes),.50f,at,y+19,yesInk,a)+7;
    at+=words(va("No %d",vote.no),.50f,at,y+19,noInk,a)+7;
    if (running()) words(va("%ds",seconds),.50f,at,y+19,muted,a);
    if (running()) fill(x,y+h-1.2f,w*remaining(),1.2f,cyan,.7f*a);
}
static void draw() {
    static int seen;
    const bool gap=cls.realtime-seen>1000;
    seen=cls.realtime;
    sync();
    if (gap) vote.closed=0;
    if (!refreshed() || (Key_GetCatcher()&(KEYCATCH_UI|KEYCATCH_CONSOLE)) || !Cvar_VariableIntegerValue("cg_draw2D") ||
        Cvar_VariableIntegerValue("st_photoMode")) return;
    if (!running()) {
        // The last count fades away when the server closes the vote.
        if (vote.closed && motion() && cls.realtime-vote.closed<260) drawCount(1-(cls.realtime-vote.closed)/260.f);
        return;
    }
    if (card()) {
        drawCard(1);
        if (!Key_GetCatcher()) CL_PersonalPic("cursor",vote.x-1,vote.y-1,13,15);
        return;
    }
    // The card dissolves as the small count takes over.
    if (vote.away && motion() && cls.realtime-vote.away<170 && vote.away-vote.opened>50) drawCard(1-(cls.realtime-vote.away)/170.f);
    drawCount(1);
}
}

void STVote_Draw() { if (cls.state==CA_ACTIVE) votePrompt::draw(); }
void STVote_Command(const char *command) {
    using votePrompt::vote;
    if (!Q_stricmpn(command,"callvote ",9)) vote.calledAt=cls.realtime;
    else if (!Q_stricmpn(command,"vote ",5) && votePrompt::running() && !vote.answer) {
        const char c=(char)tolower((unsigned char)command[5+(command[5]=='"')]);
        vote.answer=c=='y' || c=='1'?1:-1;
        vote.answeredAt=vote.away=cls.realtime;
    }
}
bool STVote_Key(int key,bool repeated) {
    using namespace votePrompt;
    if (!listening()) return false;
    if (key=='y' || key=='Y' || key=='n' || key=='N') {
        if (!repeated) put(key=='y' || key=='Y');
        return true;
    }
    if (!card()) return false;
    if (key==A_MOUSE1) {
        // A swing already under way when the card opens is not an answer.
        if (cls.realtime-vote.opened<settle) return false;
        if (yesBox.has(vote.x,vote.y)) { put(true); return true; }
        if (noBox.has(vote.x,vote.y)) { put(false); return true; }
        // A near miss is still someone trying to vote.
        const float slack=24;
        if (vote.x>frame.x-slack && vote.x<frame.x+frame.w+slack && vote.y>frame.y-slack && vote.y<frame.y+frame.h+slack) return true;
        vote.aside=true;vote.away=cls.realtime;
        return false;
    }
    if (key==A_MOUSE2 || key==A_ESCAPE) {
        vote.aside=true;vote.away=cls.realtime;sound("back");
        return true;
    }
    return false;
}
bool STVote_Mouse(int dx,int dy) {
    using namespace votePrompt;
    if (!listening() || !card()) return false;
    vote.x=Com_Clamp(0,639,vote.x+dx*640.f/std::max(1,cls.glconfig.vidWidth));
    vote.y=Com_Clamp(0,479,vote.y+dy*480.f/std::max(1,cls.glconfig.vidHeight));
    return true;
}
// Any game module would also print its own one-line vote text. It reads the
// vote from this copy of the match state, so leaving the time out hides it.
static void STVote_HideLine(gameState_t *state) {
    if (votePrompt::refreshed() && !clc.demoplaying) state->stringOffsets[CS_VOTE_TIME]=0;
}
