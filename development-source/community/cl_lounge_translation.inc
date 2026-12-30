#ifdef _WIN32
namespace loungeTranslation {
static sttr::Worker worker;
struct Line {std::string original,translated;unsigned ticket=0;};
static std::map<uint64_t,Line> lines;
static int source=-1,target=-1;
static void reset(){
    if(source<0)return;
    worker.reset();lines.clear();source=target=-1;
}
}
extern "C" __declspec(dllexport) int ST_LoungeTranslate(uint64_t id,const char *body,int from,int to,int submit,char *output,int size){
    using namespace loungeTranslation;
    if(!body || !output || size<2 || !id || !communityService::admittedRoom || !Cvar_VariableIntegerValue("ui_stLoungeOpen"))return 0;
    if(from<0 || from>ST_TRANSLATION_LANGUAGES || to<1 || to>ST_TRANSLATION_LANGUAGES || from==to)return 0;
    if(from!=source || to!=target){reset();source=from;target=to;}
    stTranslationResult_t finished;
    while(worker.poll(finished)){
        for(auto &pair:lines)if(pair.second.ticket==finished.ticket){pair.second.translated=finished.text;break;}
    }
    auto known=lines.find(id);
    if(known==lines.end() && !submit)return 0;
    if(known==lines.end() && lines.size()>=64)lines.erase(lines.begin());
    auto &line=lines[id];
    if(line.original!=body){line={};line.original=body;}
    if(!line.ticket && submit && *body && strlen(body)<sizeof(stTranslationRequest_t::text)){
        stTranslationRequest_t request={};request.source=from;request.target=to;
        Q_strncpyz(request.text,body,sizeof(request.text));line.ticket=worker.submit(request,STTR_Directory());
    }
    if(!line.translated.empty()){
        Q_strncpyz(output,line.translated.c_str(),size);return 1;
    }
    return worker.status.load()==3?-3:worker.status.load()==2?-2:0;
}
#endif
