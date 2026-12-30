// This example uses the live painters with its own history, input and scroll
// position. Rendering never opens a channel or starts a social session.
namespace interfacePreview {
void drawChat(int elapsed) {
    using namespace focusChat;
    const int color=static_cast<int>(number("st_chatColor",-1));
    const std::string prefix=color>=0 && color<=9 ? std::string("^")+char('0'+color) : "";
    static std::array<ChannelState,Count> pages;
    static int previousColor=-10;
    if (color!=previousColor) {
        previousColor=color;
        constexpr const char *messages[]={"Jaden: ^7Meet me by the stairs.","Rosh: ^7On my way.",
            "Kyle: ^7I'll watch the bridge.","Jaden: ^7The courtyard is clear.","Rosh: ^7Ready when you are."};
        for (int page=0;page<Count;++page) {
            auto &history=pages[page].history;
            history.clear();
            for (int i=0;i<16;++i) {
                Entry e;
                e.id=i+1;
                Com_sprintf(e.stamp,sizeof(e.stamp),"[14:%02d]",20+i/3);
                e.original=i==15 ? std::string("You: ")+(prefix.empty()?colors[page]:prefix)+"Ready." :
                    messages[i%ARRAY_LEN(messages)];
                history.push_back(std::move(e));
            }
        }
    }
    const int clock=std::max(0,elapsed), cycle=clock%6000;
    const auto page=static_cast<Channel>((clock/6000)%Count);
    const bool classic=ST_ChatUsesClassic((int)number("st_chatAppearance",0),(int)number("st_menuTheme",1));
    const int anchor=Cvar_Get("cg_chatBoxHeight","350",CVAR_ARCHIVE)->integer;
    const Panel panel(number("st_chatSize",100),number("st_chatWidth",42),number("st_chatHeight",20),
                      number("st_chatOpacity",65),classic,page,chatBottom((float)Com_Clampi(190,400,anchor+33),true));
    const bool useFeed=(cls.state!=CA_ACTIVE || CL_TrialsGame() || number("st_personalChat",1)!=0) &&
        number("cg_draw2D",1)!=0 && Cvar_Get("cg_chatBox","10000",CVAR_ARCHIVE)->integer>0 &&
        !Cvar_VariableIntegerValue("st_photoMode");
    if (!useFeed || cycle<3800) {
        Scrollbar bar;
        std::string hint;
        field_t input={};
        Q_strncpyz(input.buffer,"Ready.",sizeof(input.buffer));
        input.cursor=strlen(input.buffer);
        STChat_DrawPanel(panel,page,pages[page],bar,input,hint,"Jaden",prefix,true);
    } else {
        // A short loop demonstrates the same per-line fade as incoming match messages.
        const std::deque<Notification> feed={{Public,14,0,{}},{Team,15,650,{}},{Private,14,1100,{}}};
        drawFeed(panel,feed,pages,3200,(unsigned)(cycle-3800+1100),true);
    }
}
}
