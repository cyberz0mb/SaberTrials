#include "qcommon/st_hud_layout.h"
namespace interfacePreview {
void drawSampleHud() {
    using namespace personalHud;
    if (number("cg_draw2D",1)==0) return;
    drawSampleTraining();
    // These two sliders control Saber Trials panels. Other combat HUDs use
    // their own fixed artwork and don't acquire adjustable panels in Setup.
    if ((int)number("st_hudStyle",1)!=1) {
        if (current()==Part::Hud)
            CL_PersonalText("HUD size and panel opacity apply to the Saber Trials HUD.",.62f,320,435,colorWhite,true);
        return;
    }
    ST_HudRegister();
    playerState_t sample={};
    sample.weapon=WP_SABER;
    sample.stats[STAT_HEALTH]=82;
    sample.stats[STAT_MAX_HEALTH]=100;
    sample.stats[STAT_ARMOR]=47;
    sample.fd.forcePowersKnown=1;
    sample.fd.forcePower=76;
    sample.fd.forcePowerMax=100;
    sample.fd.saberDrawAnimLevel=SS_MEDIUM;
    if (number("cg_drawStatus",1)!=0) ST_DrawCombatHud(&sample);
    if (number("cg_drawScores",1)!=0) {
        const float s=ST_HudScale(),right=640/ST_HudAspect()-5,x=right-128*s,y=ST_HudScoreTop(s,0);
        ST_HudPanel(x,y,128*s,29*s,ST_HUD_SCORE);
        ST_HudCenteredText(x+42*s,y+10*s,10*s,38*s,"Score",st_hudWhite);
        ST_HudCenteredText(x+88*s,y+7*s,15*s,42*s,"4",st_hudWhite);
    }
}
}
