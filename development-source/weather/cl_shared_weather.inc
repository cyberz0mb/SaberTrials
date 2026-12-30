#include "cl_weather_peers.inc"
#if defined(ST_PRIVATE_WEATHER_TESTING) || defined(_WIN32)
#define ST_WEATHER_INVITATIONS
#include "cl_private_weather.inc"
#endif
#if defined(_WIN32) && !defined(ST_PRIVATE_WEATHER_TESTING)
#include "cl_discord_weather.inc"
#endif

namespace stSharedWeather {
static void command() {
    using namespace stWeatherPicker;
    const std::string action=Cmd_Argv(1);
    if (action.empty() || action=="status") {
        Com_Printf("Shared weather: %s\n",message->string); return;
    }
    const int host=stPeerWeather::hostPolicy();
    if (host==1) { stPeerWeather::command(action); return; }
    if (host<0) { status("This host has disabled player weather sharing."); return; }
#if defined(_WIN32) && !defined(ST_PRIVATE_WEATHER_TESTING)
    const auto *social=STChat_WeatherSocial(false);
    const bool useEnrolled=stPrivateWeather::visible || (action=="find" &&
        (!social || !social->identity()) && stWeatherEnrollment::available());
    if (!useEnrolled && stDiscordWeather::command(action)) return;
#endif
#ifdef ST_WEATHER_INVITATIONS
    stPrivateWeather::command(action);
#else
    status("This server does not offer player weather sharing.");
#endif
}
static void init() {
    stWeatherPicker::init();
#if defined(_WIN32) && !defined(ST_PRIVATE_WEATHER_TESTING)
    stDiscordWeather::init();
#endif
#ifdef ST_PRIVATE_WEATHER_TESTING
    const char *privateTest="1";
#else
    const char *privateTest="0";
#endif
    Cvar_Get("st_wxPrivateTest",privateTest,CVAR_ROM|CVAR_TEMP|CVAR_INTERNAL);
    Cmd_AddCommand("st_sharedWeather",command,"Request, invite, accept, decline or leave player weather sharing");
}
static void frame(int now) {
    if (!stWeatherPicker::mode) return;
#if defined(_WIN32) && !defined(ST_PRIVATE_WEATHER_TESTING)
    if (!stPrivateWeather::visible) stDiscordWeather::frame(now);
#endif
#ifdef ST_WEATHER_INVITATIONS
    #if defined(_WIN32) && !defined(ST_PRIVATE_WEATHER_TESTING)
    if (stPeerWeather::hostPolicy()==0 && stWeatherPicker::onMap()) {
        const bool enrolled=stWeatherEnrollment::available();
        if (enrolled!=bool(Cvar_VariableIntegerValue("st_wxPrivateTest")))
            Cvar_Set("st_wxPrivateTest",enrolled?"1":"0");
    }
    #endif
    if (stPeerWeather::hostPolicy()!=0) stPrivateWeather::stop(false);
#endif
    stPeerWeather::frame(now);
#ifdef ST_WEATHER_INVITATIONS
    if (stPeerWeather::hostPolicy()==0) stPrivateWeather::frame(now);
#endif
}
static void shutdown() {
    if (!stWeatherPicker::mode) return;
    stPeerWeather::disconnect();
#if defined(_WIN32) && !defined(ST_PRIVATE_WEATHER_TESTING)
    stDiscordWeather::stop();
#endif
#ifdef ST_WEATHER_INVITATIONS
    stPrivateWeather::shutdown();
#endif
    Cmd_RemoveCommand("st_sharedWeather");
}
}
void CL_WeatherPeerDisconnect() {
    if (!stWeatherPicker::mode) return;
    stPeerWeather::disconnect();
#if defined(_WIN32) && !defined(ST_PRIVATE_WEATHER_TESTING)
    stDiscordWeather::stop();
#endif
#ifdef ST_WEATHER_INVITATIONS
    stPrivateWeather::stop(stPeerWeather::hostPolicy()==0);
#endif
}
