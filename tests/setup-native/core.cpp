#include "st_setup_core.h"
#include "st_display_policy.h"
#include "st_lighting_policy.h"
#include "../../development-source/compatibility/st_splash.h"
#include <cassert>
#include <iostream>

static void checkDisplayRecovery() {
 using namespace stDisplay;
 const Rect laptop{0,0,1680,1050}, external{-2560,0,2560,1440};
 assert(!fits(2560,1440,laptop));
 assert(!fits(1280,1080,laptop));
 assert(!fits(0,0,laptop));
 assert(fits(1680,1050,laptop) && fits(1280,720,laptop));
 Watch watch;
 watch.current=external;
 assert(!watch.changed(laptop,100));
 assert(!watch.changed({},400));
 assert(!watch.changed(laptop,600));
 assert(!watch.changed(laptop,1099));
 assert(watch.changed(laptop,1100));
 assert(!watch.changed(laptop,2000));
 watch.queued=true;
 assert(!watch.changed(external,2200) && !watch.changed(external,2900));
 watch.queued=false;
 assert(!watch.changed(external,0xffffff00u));
 assert(watch.changed(external,244));
 assert(same(watch.current,external));
}

static void checkLightingBudget() {
 using namespace stLighting;
 FrameBudget budget;
 std::uint32_t now=0xfffffff0u; // Monotonic millisecond clock wraps during a long session.
 budget.reset(Quality);
 budget.sample(now,125);
 auto frames=[&](int count,unsigned milliseconds) {
  for(int i=0;i<count;++i) budget.sample(now+=milliseconds,125);
 };
 frames(500,16);
 assert(budget.tier==Quality); // Two slow windows are still a transient load.
 frames(250,16);
 assert(budget.tier==Balanced);
 frames(750,16);
 assert(budget.tier==Performance);
 frames(3500,8);
 assert(budget.tier==Performance);
 frames(500,8);
 assert(budget.tier==Balanced);
 frames(4000,8);
 assert(budget.tier==Quality);
 budget.reset(Balanced);
 frames(500,16);
 budget.sample(now+=800,125); // A loading hitch must discard the partial decision.
 frames(250,16);
 assert(budget.tier==Balanced);
 budget.pause();
 frames(5000,8);
 assert(budget.tier==Balanced);
 assert(backend("rd-vanilla")==Vanilla && backend("rd-rend2")==Rend2 && backend("rd-vulkan")==Vulkan);
 assert(backend("other")==0);
 for (const auto &s:settings) {
  assert(strcmp(s.name,"r_stVulkanHDR") && strcmp(s.name,"r_stSunHour") && strcmp(s.name,"r_gamma"));
  if (s.adaptive) assert(!strcmp(s.name,"cg_shadows") || !strcmp(s.name,"r_dlightMode") ||
                         (!strcmp(s.name,"r_stRayBounce") && s.renderers==Vulkan));
  for (const auto &other:settings)
   assert(&s==&other || strcmp(s.name,other.name) || !(s.renderers & other.renderers));
 }
 auto tierValue=[](const char *name,unsigned selected,Tier tier) {
  for (const auto &s:settings) if (!strcmp(name,s.name) && (s.renderers&selected)) return s.values[tier];
  return (const char*)nullptr;
 };
 for (const auto backend:{Rend2,Vulkan}) {
  assert(!strcmp(tierValue("r_stLampReach",backend,Quality),"4"));
  assert(!strcmp(tierValue("r_stIndirectLight",backend,Quality),"1"));
  assert(!strcmp(tierValue("r_stAmbientFill",backend,Quality),"0.025"));
  assert(!strcmp(tierValue("r_stShadowSoftness",backend,Quality),"75"));
  assert(!strcmp(tierValue("r_stLampShadows",backend,Quality),"1"));
 }
 assert(!tierValue("r_stLampReach",Vanilla,Quality));
 assert(!tierValue("r_shadowMapSize",Vulkan,Quality));
 assert(!tierValue("r_stSunShadowQuality",Rend2,Quality));
 assert(!tierValue("r_stRayBounce",Rend2,Quality));
 assert(!strcmp(tierValue("r_stRayBounce",Vulkan,Performance),"0"));
 assert(!strcmp(tierValue("r_stRayBounce",Vulkan,Quality),"1"));
 assert(!strcmp(tierValue("r_ssao",Rend2,Quality),"0"));
 // With Rend2's stock near plane and split bias, every offered tier must
 // leave a positive first cascade. Smaller far distances can invert it.
 for (const auto tier:{Performance,Balanced,Quality}) {
  const double nearPlane=4.0, farPlane=atof(tierValue("r_shadowCascadeZFar",Rend2,tier));
  const double first=(nearPlane*pow(farPlane/nearPlane,1.0/3)+(farPlane-nearPlane)/3)/2-320;
  assert(first>nearPlane);
 }
}
int main(){
 checkDisplayRecovery();
 checkLightingBudget();
 STSplashRect title;
 int stock=1,wide=2;
 auto stockOnly=[&](const char* path){return !strcmp(path,"menu/splash") ? &stock : nullptr;};
 auto both=[&](const char* path){return !strcmp(path,"menu/splash_16_9") ? &wide : &stock;};
 assert(ST_SplashImage(1920,1080,stockOnly,title)==&stock);
 assert(title.x==240 && title.y==0 && title.w==1440 && title.h==1080);
 assert(ST_SplashImage(5760,1080,both,title)==&wide);
 assert(title.x==1920 && title.y==0 && title.w==1920 && title.h==1080);
 assert(ST_SplashImage(1024,768,both,title)==&stock && title.x==0 && title.w==1024);
 assert(ss::number("0.125",0,1,false,"0"));
 assert(!ss::number("nan",0,1,false,"0"));
 assert(!ss::number("1;quit",0,1,false,"0"));
 assert(!ss::number("1.5",0,10,true,"0"));
 assert(ss::number("999",0,100,true,"999")); // Existing custom value survives untouched.
 assert(!ss::number("998",0,100,true,"999"));
 stc::Draft d;stc::Snapshot live;live.vars["rate"]="25000";live.vars["s_volume"]="0.5";
 d.open(live);d.value.vars["s_volume"]="0.8";live.vars["s_volume"]="0.2";assert(!d.canApply(live));
 ss::DisplayTest test;test.begin(100);assert(test.remaining(101)==15);assert(!test.expired(15099));assert(test.expired(15100));
 test.keep();assert(!test.expired(20000));
 stc::Snapshot display;for(const char* n:ss::displayNames())display.vars[n]=!strcmp(n,"cl_renderer")?"rd-vanilla":"0";
 assert(ss::recoveryValid(display));display.vars["fs_game"]="other";assert(!ss::recoveryValid(display));
 display.vars.erase("fs_game");display.vars["cl_renderer"]="bad;quit";assert(!ss::recoveryValid(display));
 assert(ss::restartKind("r_picmip")==1);assert(ss::restartKind("s_khz")==2);assert(ss::restartKind("rate")==0);
 std::cout<<"Setup validation, conflict and recovery contracts passed\n";
}
