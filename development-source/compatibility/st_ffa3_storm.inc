// Cosmetic storms on the benchmark map. Airborne detail is local to the view,
// but motion and strike timing use the weather authority's clock and seed.
void (QDECL *weatherThunder)(const float *, unsigned, int);
unsigned lastThunderSeed;
int lastThunderAge = -1;
WeatherColumn stormColumns[7][7][6];

void DrawBlowingMaterial(const refdef_t &view, int detail, const stwx::Frame &w) {
    const bool sand = w.state == stwx::Sandstorm;
    const bool snow = w.state == stwx::Blizzard;
    const float wind = SurfaceSetting(WindResponse) * .01f;
    const float angle = w.windDegrees * .01745329252f;
    const float dx = std::cos(angle), dy = std::sin(angle);
    const double seconds = ST_WeatherAnimationTime() * .001;
    const double travel = seconds * (24.f + .85f*w.wind) * wind;
    constexpr float cell = 94.f;
    const int cx = int(std::floor((view.vieworg[0]-travel*dx)/cell));
    const int cy = int(std::floor((view.vieworg[1]-travel*dy)/cell));
    const int count = 1 + int((2 + detail*1.5f)*w.budget);
    for (int y=cy-3; y<=cy+3; ++y) for (int x=cx-3; x<=cx+3; ++x) {
        for (int lane=0; lane<count; ++lane) {
            const unsigned key = WeatherHash(unsigned(x)*3943u ^ unsigned(y)*7919u ^ unsigned(lane)*15731u ^ unsigned(w.seed));
            if (WeatherUnit(key+9)*100.f >= w.intensity) continue;
            const float phase = WeatherUnit(key+5)*6.2831853f;
            const float wave = float(std::sin(seconds*.83 + phase));
            vec3_t pos = {float((x+WeatherUnit(key))*cell+travel*dx)-6.f*dy*wave,
                          float((y+WeatherUnit(key+1))*cell+travel*dy)+6.f*dx*wave, view.vieworg[2]};
            vec3_t delta;
            VectorSubtract(pos,view.vieworg,delta);
            const float distance = VectorLength(delta);
            if (distance>275.f || DotProduct(delta,view.viewaxis[0]) < -24.f) continue;
            // Quantize only the collision cache. The drawn receiver and wind
            // trajectories move continuously. Recheck the exact drifting point below.
            vec3_t probe = {std::floor(pos[0]/12.f)*12.f+6.f,std::floor(pos[1]/12.f)*12.f+6.f,pos[2]};
            auto &column = stormColumns[WeatherGridSlot(x)][WeatherGridSlot(y)][lane];
            if (!WeatherStaticSkyAt(probe,&column) || !column.ground) continue;
            const float level = WeatherUnit(key+3);
            const bool low = snow || (sand && lane%3!=2);
            pos[2] = column.bottom + (low ? 3.f+23.f*level*level : 15.f+135.f*level) + (low?2.f:9.f)*wave;
            if (pos[2]>=column.top || !WeatherSkyAt(pos)) continue;
            VectorSubtract(pos,view.vieworg,delta);
            const float alpha = stcloud::smooth((275.f-distance)/75.f)*stcloud::smooth(VectorLength(delta)/30.f);
            if (!WeatherPolyRoom()) return;
            vec3_t across, up;
            const float radius = (low ? 5.f : 11.f) + (low ? 12.f : 20.f)*level;
            VectorScale(view.viewaxis[1],radius,across);
            VectorScale(view.viewaxis[2],radius*(low ? .25f : .68f),up);
            WeatherQuad(steamMaterial,pos,across,up,snow ? 207 : sand ? 174 : 145,
                        snow ? 221 : sand ? 132 : 133,snow ? 230 : sand ? 79 : 112,
                        byte(alpha*(sand ? 65.f : 42.f)));
            if (sand && low && lane%2==0) {
                VectorScale(view.viewaxis[1],.65f,across);
                VectorScale(view.viewaxis[2],.36f,up);
                WeatherQuad(snowMaterial,pos,across,up,183,149,105,byte(alpha*141.f));
            }
        }
    }
}

void BenchmarkLightning(const refdef_t &view,const stwx::Frame &w,bool exposed) {
    const int elapsed = ST_WeatherAnimationTime();
    constexpr int period = 11400;
    const unsigned key = WeatherHash(unsigned(w.seed) ^ unsigned(elapsed/period)*15731u);
    const int age = elapsed%period - (1300+int(WeatherUnit(key)*3600.f));
    const int delay = 550 + int(WeatherUnit(key+1)*1150.f);
    // The two sources sit in the open Tatooine courtyards. They remain fixed as
    // the camera turns. Use a soft single pulse and the existing world light pass.
    const vec3_t positions[] = {{675,1375,192},{-1050,-900,310}};
    const float *strike = positions[key%2];
    const bool heard = lastThunderAge>=0 && lastThunderAge<delay && age>=delay && age-delay<450 && key==lastThunderSeed;
    lastThunderSeed=key;
    lastThunderAge=age;
    if (heard && weatherThunder && w.intensity>0) {
        vec3_t dir, sound;
        VectorSubtract(strike,view.vieworg,dir);
        VectorNormalize(dir);
        VectorMA(view.vieworg,120.f,dir,sound);
        weatherThunder(sound,key,int((exposed?145.f:58.f)*w.intensity*.01f));
    }
    if (!exposed || age<0 || age>490) return;
    const float pulse = stcloud::smooth(age/55.f)*std::exp(-age/140.f)*(.01f*w.intensity);
    for (int i=0;i<3;i++) tr.refdef.stClouds.light[i] += pulse*.48f;
    if (DistanceSquared(view.vieworg,strike) > 1300.f*1300.f || !WeatherSkyAt(strike) ||
        !FogLightVisible(view,strike)) return;
    const int start = r_numdlights;
    RE_AddLightToScene(strike,460.f,.37f*pulse,.49f*pulse,.70f*pulse);
    tr.refdef.num_dlights += r_numdlights-start;
}
