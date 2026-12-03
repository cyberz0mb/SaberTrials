#include "st_translation_core.h"
static sttr::Worker stTranslator;
static cvar_t *stTranslate,*stTranslateSource,*stTranslateTarget;
static bool stTranslationPrepared;
#ifdef _WIN32
static std::wstring STTR_Directory() {
    wchar_t executable[32768];DWORD count=GetModuleFileNameW(nullptr,executable,32768);
    if(!count || count==32768)return {};
    std::wstring path(executable,count);size_t slash=path.find_last_of(L"\\/");
    return slash==std::wstring::npos ? std::wstring() : path.substr(0,slash)+L"\\translator";
}
#endif

void STTR_Init() {
    stTranslate=Cvar_Get("st_translate","0",CVAR_ARCHIVE);
    stTranslateSource=Cvar_Get("st_translateSource","0",CVAR_ARCHIVE);
    stTranslateTarget=Cvar_Get("st_translateTarget","1",CVAR_ARCHIVE);
    Cvar_Get("st_translateOriginal","1",CVAR_ARCHIVE);
    Cvar_Get("st_translationStatus","Off",CVAR_ROM|CVAR_TEMP|CVAR_INTERNAL);
}
void STTR_Reset() {stTranslator.reset();stTranslationPrepared=false;}
void STTR_Shutdown() {stTranslator.shutdown();}
void STTR_Frame() {
    static int lastEnabled=-1,lastSource=-1,lastTarget=-1,lastStatus=-1;
    if(!stTranslate)return;
    if(lastEnabled!=stTranslate->integer || lastSource!=stTranslateSource->integer || lastTarget!=stTranslateTarget->integer) {
        STTR_Reset();lastEnabled=stTranslate->integer;lastSource=stTranslateSource->integer;lastTarget=stTranslateTarget->integer;
        lastStatus=-1;
    }
#ifdef _WIN32
    if(lastEnabled && !stTranslationPrepared && cls.state==CA_ACTIVE) {
        stTranslator.prepare(lastSource,lastTarget,STTR_Directory());
        stTranslationPrepared=true;
    }
#endif
    int status=stTranslator.status.load();
    if(lastStatus!=status) {
        const char *message=!lastEnabled?"Off":status==2?"Translator unavailable; showing original chat":
            status==3?"Language pack unavailable; showing original chat":status==4?"Translating - offline":
            status==1?"Ready - offline":"Ready for chat - offline";
        Cvar_Set("st_translationStatus",message);lastStatus=status;
    }
}
static void STChat_TranslationRequested(unsigned,const stTranslationRequest_t *);
static void STChat_TranslationReady(const stTranslationResult_t *);
static unsigned STTR_Submit(const stTranslationRequest_t *request) {
    if(!request || !stTranslate || !stTranslate->integer || cls.state!=CA_ACTIVE)return 0;
    if(request->source!=stTranslateSource->integer || request->target!=stTranslateTarget->integer)return 0;
#ifdef _WIN32
    unsigned ticket=stTranslator.submit(*request,STTR_Directory());
    STChat_TranslationRequested(ticket,request); return ticket;
#else
    return 0;
#endif
}
static qboolean STTR_Poll(stTranslationResult_t *result) {
    if (!result || !stTranslate || !stTranslate->integer || !stTranslator.poll(*result)) return qfalse;
    STChat_TranslationReady(result);return qtrue;
}
