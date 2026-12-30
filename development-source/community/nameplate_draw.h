/* Shared 640 x 480 layout. Both modules feed this painter the same art, text and proportions. */
#ifndef ST_NAMEPLATE_DRAW_H
#define ST_NAMEPLATE_DRAW_H
#include <math.h>
#include "emblem_catalog.h"
#include "profile_font.h"
#include "../game/st_tffa_teams.h"
static const float *STPlateTeamColor(int gametype, int team) {
    /* PUG uses GT_TEAM and rotates players between the active teams. */
    if ((gametype == GT_TEAM || gametype == GT_CTF) && ST_TffaEnabled(team, ST_TFFA_MAX_TEAMS))
        return ST_TffaColor(team);
    return NULL;
}
enum { STP_MODE, STP_STYLE, STP_SIZE, STP_AVSIZE, STP_EMSIZE, STP_ALPHA, STP_GLOW,
       STP_RANGE, STP_OFFSET, STP_AV, STP_EM, STP_NAME, STP_FRAME, STP_TIP, STP_SCALE, STP_FADE, STP_COUNT };
typedef struct { const char *key,*label; int low,high,initial; } stPlateSetting;
static const stPlateSetting stPlateSettings[STP_COUNT]={
    {"st_plateMode","Visibility",0,2,1},{"st_plateStyle","Appearance",0,1,1},
    {"st_plateSize","Overall size",60,160,100},{"st_plateAvatarSize","Avatar size",60,140,100},
    {"st_plateEmblemSize","Emblem size",60,140,100},{"st_plateOpacity","Opacity",20,100,95},
    {"st_plateGlow","Glow",0,100,55},{"st_plateRange","Visibility distance",128,2048,768},
    {"st_plateOffset","Height above head",0,48,6},{"st_plateShowAvatar","Avatar",0,1,1},
    {"st_plateShowEmblem","Emblem",0,1,1},{"st_plateShowName","Player name",0,1,1},
    {"st_plateFrame","Decorative frame",0,1,1},{"st_plateIndicator","Downward indicator",0,1,1},
    {"st_plateScaleDistance","Scale with distance",0,1,1},{"st_plateFadeDistance","Fade with distance",0,1,1}
};
static int STPlateClamp(int k,int val){
    return val<stPlateSettings[k].low?stPlateSettings[k].low:val>stPlateSettings[k].high?stPlateSettings[k].high:val;
}
static void STPlateValues(int *v){
    int i;char s[24];
    for(i=0;i<STP_COUNT;i++){trap->Cvar_VariableStringBuffer(stPlateSettings[i].key,s,sizeof(s));
        v[i]=STPlateClamp(i,*s?atoi(s):stPlateSettings[i].initial);}
}
static float STPlateDistanceScale(const int *v,float distance){
    return v[STP_SCALE]?Com_Clamp(.77f,1.18f,1.20f-.0006f*distance):1.f;
}
static float STPlateDistanceAlpha(const int *v,float distance){
    if(distance>=v[STP_RANGE])return 0;
    return v[STP_FADE]?Com_Clamp(0.f,1.f,(v[STP_RANGE]-distance)/(v[STP_RANGE]*.24f)):1.f;
}
static int STPlateLocalPack(void){
    static int has=-1;
    if(has<0){fileHandle_t f=0;has=trap->FS_Open(ST_EMBLEM_LOCAL_MARKER,&f,FS_READ)>0;if(f)trap->FS_Close(f);}
    return has;
}
static qhandle_t STPlateArt(const char *n){return trap->R_RegisterShaderNoMip(n);}
static void STPlateQuad(qhandle_t tex,float x,float y,float w,float h,float u,float v,float u2,float v2,const float *c){
    if(!tex||w<=0||h<=0)return;
    trap->R_SetColor(c);trap->R_DrawStretchPic(x,y,w,h,u,v,u2,v2,tex);
}
static void STPlateSlice(const char *art,float x,float y,float w,float h,float aspect,const float *ink){
    qhandle_t tex=STPlateArt(art);
    float cap=fminf(w*.24f,h*.68f*aspect),accent=fminf(w-2*cap,h*1.44f*aspect);
    float xcut[6]={x,x+cap,x+(w-accent)*.5f,x+(w+accent)*.5f,x+w-cap,x+w};
    const float u[6]={0,.21f,.27f,.75f,.79f,1};int i;
    for(i=0;i<5;i++)STPlateQuad(tex,xcut[i],y,xcut[i+1]-xcut[i],h,u[i],0,u[i+1],1,ink);
}
/* Hardware-independent circular mask, also used for rectangular stock bot portraits
   and for the importer's original texture with a cropped UV rectangle. */
static void STPlateCircle(qhandle_t tex,float x,float y,float w,float h,float u,float v,float uw,float vh,const float *ink){
    int i,rows=(int)fminf(100.f,fmaxf(20.f,h*1.2f));
    for(i=0;i<rows;i++){
        float a=(float)i/rows,b=(float)(i+1)/rows,dy=a+b-1,half=.5f*sqrtf(fmaxf(0,1-dy*dy));
        STPlateQuad(tex,x+(.5f-half)*w,y+a*h,2*half*w,(b-a)*h,
                    u+(.5f-half)*uw,v+a*vh,u+(.5f+half)*uw,v+b*vh,ink);
    }
}
static void STPlateAvatar(qhandle_t tex,const unsigned char *thumb,float x,float y,float w,float h,float alpha,const float *teamColor){
    vec4_t ink={1,1,1,alpha};
    if(thumb){
        int row,col,end;qhandle_t white=STPlateArt("white");
        for(row=0;row<16;row++){
            float dy=(row+.5f)/8.f-1.f,half=sqrtf(fmaxf(0,1-dy*dy))*8.f;
            for(col=0;col<16;col=end){
                const unsigned char *px=thumb+(row*16+col)*3;
                float left,right;for(end=col+1;end<16&&!memcmp(px,thumb+(row*16+end)*3,3);end++){}
                left=fmaxf(8-half,(float)col);right=fminf(8+half,(float)end);
                ink[0]=px[0]/255.f;ink[1]=px[1]/255.f;ink[2]=px[2]/255.f;
                STPlateQuad(white,x+left*w/16,y+row*h/16,(right-left)*w/16,h/16,0,0,1,1,ink);
            }
        }
    }else if(tex) STPlateCircle(tex,x,y,w,h,0,0,1,1,ink);
    else {
        if(teamColor)VectorCopy(teamColor,ink);
        else {ink[0]=.09f;ink[1]=.82f;ink[2]=1;}
        STPlateQuad(STPlateArt("ui/assets/sabertrials/main/emblem"),x+w*.11f,y+h*.11f,w*.78f,h*.78f,0,0,1,1,ink);
    }
    if(teamColor)VectorCopy(teamColor,ink);
    else ink[0]=ink[1]=ink[2]=1;
    STPlateQuad(STPlateArt(teamColor?"gfx/st_profile/avatar_ring_team":"gfx/st_profile/avatar_ring"),x,y,w,h,0,0,1,1,ink);
    trap->R_SetColor(NULL);
}
static void STPlateMark(const stEmblemDef *em,float cx,float y,float h,float aspect,unsigned rgb,float alpha,int small){
    vec4_t tint={((rgb>>16)&255)/255.f,((rgb>>8)&255)/255.f,(rgb&255)/255.f,alpha};
    if(em&&em->id)STPlateQuad(STPlateArt(small?em->smallPath:em->path),cx-h*aspect*.5f,y,h*aspect,h,0,0,1,1,tint);
}
/* ASCII uses the shipped Saber Trials font atlas at native aspect. The engine
   handles its supported international character sets and their original bytes. */
static float STPlateText(const char *s,float x,float mid,float glyph,float aspect,float alpha,int paint){
    const unsigned char *c=(const unsigned char*)s;float start=x,unit=glyph/34.f;
    vec4_t ink={.87f,.98f,1,alpha};qhandle_t tex;
    for(;*c;c++)if(*c<32||*c>126)break;
    if(*c){
        if(ST_UTF8Valid(s)){
            float width=0,fontScale=glyph/13.f,y=mid-glyph*.66f;
#ifdef ST_PROFILE_UI_TEXT
            if(trap->MenuText)width=trap->MenuText(s,fontScale,x,y,paint?ink:NULL);
#else
            static int engineText=-1;
            if(engineText<0){char capability[8];trap->Cvar_VariableStringBuffer("cl_stProfileUnicode",capability,sizeof(capability));engineText=atoi(capability)==1;}
            if(engineText){
                width=(float)trap->R_Font_StrLenPixels(s,ST_PROFILE_UNICODE_FONT,fontScale);
                if(paint&&width>0)trap->R_Font_DrawString((int)x,(int)y,s,ink,ST_PROFILE_UNICODE_FONT,-1,fontScale);
            }
#endif
            if(width>0)return width;
        }
        int font=trap->R_RegisterFont("ergoec");float scale=glyph/20.f;
        if(paint)trap->R_Font_DrawString((int)x,(int)(mid-.5f*trap->R_Font_HeightPixels(font,scale)),s,ink,font|STYLE_DROPSHADOW,-1,scale);
        return trap->R_Font_StrLenPixels(s,font,scale);
    }
    tex=paint?STPlateArt("ui/assets/sabertrials/rich/type"):0;
    for(c=(const unsigned char*)s;*c;c++){
        int idx;float u,v;
        if(Q_IsColorString((const char*)c)){
            int k=ColorIndex(c[1]);memcpy(ink,g_color_table[k],3*sizeof(float));
            if(ink[0]+ink[1]+ink[2]<.12f)ink[0]=ink[1]=ink[2]=.44f;
            else if(ink[0]+ink[1]+ink[2]<1.15f){ink[0]=.18f+.82f*ink[0];ink[1]=.18f+.82f*ink[1];ink[2]=.18f+.82f*ink[2];}
            c++;continue;
        }
        idx=*c-32;u=(idx%16)*64.f/1024;v=(idx/16)*80.f/1024;
        if(paint)STPlateQuad(tex,x-6*unit*aspect,mid-26*unit,64*unit*aspect,80*unit,u,v,u+64.f/1024,v+80.f/1024,ink);
        x+=richAdvance[idx]*unit*aspect;
    }
    return x-start;
}
/* cx/tipY identifies the same physical spot irrespective of the selected components. */
static void STPlatePaint(float cx,float tipY,float base,float aspect,float limit,float visibility,const int *v,
                         const char *name,qhandle_t portrait,const unsigned char *thumb,unsigned badge,unsigned rgb,const float *teamColor){
    float h=base*v[STP_SIZE]*.01f,alpha=visibility*v[STP_ALPHA]*.01f;
    float gap=h*.13f*aspect,pad=h*.24f*aspect,glyph=h*.37f,mid,tw,av,em,total,left,pos,y,tip;
    const stEmblemDef *mark=badge&&v[STP_EM]?STEmblemAvailable(badge,STPlateLocalPack()):NULL;
    vec4_t ink={1,1,1,alpha};
    if(!name||alpha<=0||!v[STP_MODE])return;
    if(!v[STP_STYLE]){
        tw=STPlateText(name,0,0,glyph,aspect,alpha,0);if(tw>limit){glyph*=limit/tw;tw=limit;}
        STPlateText(name,cx-.5f*tw,tipY-h*.48f,glyph,aspect,alpha,1);trap->R_SetColor(NULL);return;
    }
    av=v[STP_AV]?h*.66f*v[STP_AVSIZE]*.01f:0;
    em=mark?h*.62f*v[STP_EMSIZE]*.01f:0;
    tw=v[STP_NAME]?STPlateText(name,0,0,glyph,aspect,alpha,0):0;
    total=2*pad+(av?av*aspect+gap:0)+(em?em*aspect+gap:0);
    if(tw>0 && total+tw>limit){float fit=fmaxf(1,limit-total);glyph*=fit/tw;tw=fit;}
    if(!tw&&!av&&!em)return;
    total+=tw;left=cx-total*.5f;
    tip=v[STP_TIP]?h*.20f:0;y=tipY-tip-h;mid=y+.505f*h;
    if(teamColor)VectorCopy(teamColor,ink);
    if(v[STP_FRAME]){
        STPlateSlice(teamColor?"gfx/st_profile/plate_team":"gfx/st_profile/plate",left,y,total,h,aspect,ink);
        if(v[STP_GLOW]){ink[3]=alpha*v[STP_GLOW]*.0055f;STPlateSlice(teamColor?"gfx/st_profile/plate_light_team":"gfx/st_profile/plate_light",left,y,total,h,aspect,ink);ink[3]=alpha;}
    }
    if(tip)STPlateQuad(STPlateArt(teamColor?"gfx/st_profile/pointer_team":"gfx/st_profile/pointer"),cx-tip*aspect,tipY-tip,tip*2*aspect,tip,0,0,1,1,ink);
    pos=left+pad;
    if(av){STPlateAvatar(portrait,thumb,pos,mid-av*.5f,av*aspect,av,alpha,teamColor);pos+=av*aspect+gap;}
    if(tw){STPlateText(name,pos,mid,glyph,aspect,alpha,1);pos+=tw;}
    if(em)STPlateMark(mark,pos+gap+em*aspect*.5f,mid-em*.5f,em,aspect,rgb,alpha,em<32);
    trap->R_SetColor(NULL);
}
#endif
