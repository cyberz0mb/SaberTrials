static void CheckSurfaceWeather() {
    view.rdflags=0; closedRoom=waterFloor=false; fixtureBsp.active=false; fixtureLamp=false;
    tr.refdef.num_entities=tr.refdef.num_dlights=0; fogCvar.value=0; VectorSet(view.vieworg,0,0,8); AxisClear(view.viewaxis);
    modeCvar.integer=3; modeCvar.value=3; R_LocalWeatherMapLoaded(); ST_UpdateWeatherFrame(1000);
    auto set=[](STSurfaceOption key,float value) { surfaceCvars[key]->value=value;surfaceCvars[key]->integer=(int)value; };
    set(Puddles,1); set(PuddleDensity,100); set(WetSurfaces,1); set(SnowCover,1);
    set(OtherTracks,1); set(SnowTracks,1); set(Displacement,1); set(TraceDensity,100);
    for(int i=0;i<NumMats;++i) surfaceMaterials[i]=1+i;
    stwx::Frame climate; climate.source=stwx::Client; climate.drying=100; climate.melt=0;
    climate.maxDepth=100; climate.accumulation=100; climate.intensity=100;
    SurfaceFilm simulation; simulation.advance(0,true,false,1.f,climate,35.f,weatherBenchmarkMap); simulation.advance(25000,true,false,1.f,climate,35.f,weatherBenchmarkMap);
    require(simulation.wet>.99f && simulation.puddle>.99f,"rain gradually wets surfaces and fills localized puddles");
    simulation.advance(28000,false,false,0.f,climate,35.f,weatherBenchmarkMap);
    require(simulation.wet<1.f && simulation.puddle<1.f && simulation.puddle>0.f,"wetness and puddles gradually evaporate");
    simulation.advance(88000,false,true,1.f,climate,35.f,weatherBenchmarkMap); float retained=simulation.snow;
    simulation.advance(148000,false,false,1.f,climate,35.f,weatherBenchmarkMap);
    require(retained>.99f && simulation.snow==retained,"snow remains when melting is disabled");
    climate.melt=100; simulation.advance(168000,false,false,1.f,climate,35.f,weatherBenchmarkMap);
    require(simulation.snow<retained && simulation.snow>0.f,"melt rate reduces the stored snow depth");
    stwx::Policy cycle; cycle.state=stwx::Snowfall; cycle.previous=stwx::Rainfall;
    cycle.start=7500; cycle.cycle=15; cycle.transition=4; cycle.melt=1; cycle.intensity=100;
    cycle.accumulation=100; cycle.maxDepth=100; cycle.seed=23;
    char wire[128]; stwx::encode(cycle,wire,sizeof(wire));
    SurfaceTimeline onTime,late; SurfaceFilm accumulated;
    for (int now=cycle.start; now<=133000; now+=19) accumulated=onTime.sample(cycle,wire,stwx::Server,now);
    accumulated=onTime.sample(cycle,wire,stwx::Server,133000);
    auto guest=late.sample(cycle,wire,stwx::Shared,133000);
    require(accumulated.snow>0.f && guest.snow==accumulated.snow && guest.wet==accumulated.wet &&
            guest.puddle==accumulated.puddle,"late arrival reproduces deposits through multiple weather transitions");
    onTime.sample(cycle,wire,stwx::Server,8500);
    const auto replay=onTime.sample(cycle,wire,stwx::Server,133000);
    require(replay.snow==guest.snow && replay.wet==guest.wet,"weather clock rewind reconstructs the same surface film");
    stwx::Policy snowfall;
    snowfall.start=1000; snowfall.state=snowfall.previous=stwx::Snowfall;
    snowfall.melt=0; snowfall.transition=0;
    SurfaceTimeline controller,follower;
    stwx::encode(snowfall,wire,sizeof(wire));
    const auto packed=controller.sample(snowfall,wire,stwx::Client,21000);
    follower.sample(snowfall,wire,stwx::Shared,26000);
    auto rain=snowfall;
    rain.start=21000; rain.previous=snowfall.state; rain.state=stwx::Rainfall;
    stwx::encode(rain,wire,sizeof(wire));
    const auto rainOnSnow=controller.sample(rain,wire,stwx::Client,30000);
    {
        // This client never received the original snow policy. Reconnect just
        // before the new snapshot clock, then advance into the rain.
        auto checkpoint=packed;
        checkpoint.time=rain.start;
        char hostWire[64];
        stwx::encodeGround(checkpoint,wire,hostWire,sizeof(hostWire));
        SurfaceTimeline newArrival;
        require(newArrival.sample(rain,wire,stwx::Server,rain.start-30,hostWire).snow==0.f,
                "a checkpoint can precede the interpolated render clock");
        const auto joined=newArrival.sample(rain,wire,stwx::Server,30000,hostWire);
        require(std::fabs(joined.snow-rainOnSnow.snow)<.00011f &&
                std::fabs(joined.wet-rainOnSnow.wet)<.00011f &&
                std::fabs(joined.puddle-rainOnSnow.puddle)<.00011f,
                "a fresh server client reconstructs deposits from a previous weather policy");
        stwx::GroundFilm invalid;
        require(!stwx::decodeGround(hostWire,"other policy",invalid) &&
                !stwx::decodeGround("1.2147483648.0.0.0.0",wire,invalid) &&
                !stwx::decodeGround("1.1.0.0.0.10001",wire,invalid),
                "mismatched and out-of-range surface checkpoints are ignored");
    }
    const auto delayed=follower.sample(rain,wire,stwx::Shared,30000);
    require(packed.snow>0.f && rainOnSnow.snow==packed.snow && delayed.snow==packed.snow &&
            delayed.wet==rainOnSnow.wet && delayed.wet>0.f,"a late weather update preserves the same snow through rain when melting is off");
    rain.wind=75;
    stwx::encode(rain,wire,sizeof(wire));
    require(follower.sample(rain,wire,stwx::Shared,31000).snow==packed.snow,"editing wind preserves snow carried from the previous weather");
    follower.base=SurfaceFilm{}; follower.resetAt=31000;
    require(follower.sample(rain,wire,stwx::Shared,32000).snow==0.f,"a manual surface reset clears carried snow");
    SurfaceTimeline edits;
    stwx::encode(snowfall,wire,sizeof(wire));
    const auto beforeEdit=edits.sample(snowfall,wire,stwx::Shared,21000);
    snowfall.snow=0;
    stwx::encode(snowfall,wire,sizeof(wire));
    require(edits.sample(snowfall,wire,stwx::Shared,21000).snow==beforeEdit.snow &&
            edits.sample(snowfall,wire,stwx::Shared,41000).snow==beforeEdit.snow,"turning down the snowfall rate stops new snow and preserves the pack");
    SurfacePatch open; BuildPatch(open,0,0,0,false);
    require(open.exposed && open.count>0 && open.normal[2]>.95f,"an exposed slope receives a clipped patch");
    surfacePatches[0][0]=open; surfacePatches[1][0]=SurfacePatch{};
    vec3_t edge; VectorCopy(open.center,edge); edge[0]+=.5f*SurfaceStep;
    edge[2]-=.5f*SurfaceStep*open.normal[0]/open.normal[2];
    require(SurfaceInterior(open,open.center) && !SurfaceInterior(open,edge),
            "a deposit tapers to a missing or sheltered adjoining floor");
    BuildPatch(surfacePatches[1][0],1,0,0,false);
    require(SurfaceInterior(open,edge),"adjoining exposed floors share uninterrupted coverage");
    closedRoom=true; SurfacePatch covered; BuildPatch(covered,0,0,0,false);
    require(!covered.exposed && covered.count==0,"overhead architecture blocks accumulation and puddles");
    closedRoom=false; surfaceFilm.wet=.9f; surfaceFilm.snow=0.f; surfaceFilm.puddle=.8f;
    SurfacePatch pool;
    for (int x=-1;x<=1 && !PuddleAt(pool);++x)
        for (int y=-1;y<=1 && !PuddleAt(pool);++y) BuildPatch(pool,x,y,0,false);
    require(pool.exposed && PuddleAt(pool),"fixture contains a shallow compact puddle");
    vec3_t puddle; VectorCopy(pool.center,puddle);
    puddle[0]+=(WeatherUnit(pool.seed+29)-.5f)*16.f; puddle[1]+=(WeatherUnit(pool.seed+31)-.5f)*16.f;
    puddle[2]=floorHeight+slope*puddle[0]+3.f;
    char step[128]; std::snprintf(step,sizeof(step),"stfxcontact 1000 0 35 1 %f %f %f",puddle[0],puddle[1],puddle[2]);
    require(ReceiveSurfaceContact(step),"accept local foot placement");
    require(pendingCount==1,"a complete foot contact is queued at end of input");
    view.time=1000; DrawSurfaceContacts(view);
    require(nextTrack==1 && surfaceTracks[0].stamp && surfaceTracks[0].count==1,"wet foot acquires a clipped, oriented imprint");
    auto &mark=surfaceTracks[0]; require(mark.kind==SurfaceTrack::Water && mark.end>mark.birth && mark.end-mark.birth<=120000,"wet track lifetime bounded");
    require(mark.splash,"standing in the water ellipse displaces water");
    require(mark.front[0]>0 && mark.front[1]>0 && std::fabs(DotProduct(mark.front,mark.normal))<.001f,"imprint respects yaw and actual surface normal");
    auto total=pendingCount; ReceiveSurfaceContact("stfxcontact 1000 0 1 1 nan 0 0");
    ReceiveSurfaceContact("stfxcontact 1000 0 35 1 24 6 -13 trailing");
    require(pendingCount==total,"invalid contact rejected");
    set(Puddles,0);
    ReceiveSurfaceContact("stfxcontact 1200 1 35 1 24 6 -13"); view.time=1200; DrawSurfaceContacts(view);
    require(nextTrack==2 && surfaceTracks[1].stamp && !surfaceTracks[1].splash,"wet sole leaves a print without splashing on dry ground");
    ReceiveSurfaceContact("stfxcontact 6000 1 35 1 24 6 -13"); view.time=6000; DrawSurfaceContacts(view);
    require(nextTrack==2,"after the sole dries, damp stone alone cannot produce a splash or wet print");
    set(Puddles,1);
    for(int i=0;i<450;++i) {
        char packet[128]; int now=6200+200*i; std::snprintf(packet,sizeof(packet),"stfxcontact %d 1 15 1 %f %f %f",now,puddle[0],puddle[1],puddle[2]);
        ReceiveSurfaceContact(packet); view.time=now; r_numpolys=r_numpolyverts=0; DrawSurfaceContacts(view);
    }
    require(nextTrack==452 && ARRAY_LEN(surfaceTracks)==192 && !pendingCount,"long sessions reuse the fixed trace ring");
    stWeatherControl::current.traces=false; DrawSurfaceContacts(view);
    for (const auto &m:surfaceTracks) require(!m.end,"host can clear and block persistent traces");
    stWeatherControl::current.traces=true; surfaceFilm.snow=1.f;
    R_WeatherContactCommand("stfxreset"); require(!surfaceFilm.snow && !nextTrack,"manual surface reset clears held snow and tracks");
    STCloudField f{}; f.active=true; f.cover=.9f; f.density=1; f.volume=true; f.detail=3; f.shadows=true; f.seed=51;
    VectorSet(f.sun,.3f,.4f,.866f); VectorSet(f.light,1.f,1.f,1.f);
    vec3_t eye={0,0,0},dir={.24f,.38f,.89f}; float a=stcloud::sample(f,eye,dir).alpha;
    f.drift[0]=3500.f; float b=stcloud::sample(f,eye,dir).alpha;
    require(a>0.f && b>0.f && std::fabs(a-b)>.002f,"cloud volume responds to advected 3D density");
    f.cover=0.f; require(stcloud::sample(f,eye,dir).alpha==0.f && stcloud::shadow(f,eye)==0.f,"clear layer creates no clouds or shadows");
    f.replaceSky=true; require(stcloud::sample(f,eye,dir).alpha==1.f,"replacement sky has an opaque atmospheric background");
    f.active=false; require(stcloud::sample(f,eye,dir).alpha==0.f,"indoor or absent sky disables every cloud path");
    ri.Cvar_Set("st_wxPreviewKey","r_stLensMoisture"); ri.Cvar_Set("st_wxPreviewValue","0");
    const float saved=stLens::opt.moisture->value;
    const int worldTime=weatherLastTime;
    view.rdflags=RDF_ST_SETUP_PREVIEW|RDF_NOWORLDMODEL; tr.world=nullptr;
    frame(2500); require(!draws[9],"a dry private lens preview emits no beads");
    ri.Cvar_Set("st_wxPreviewValue","100"); frame(2500);
    require(draws[9]>0 && ST_EffectValue(stLens::opt.moisture)==saved && !stWeatherControl::inPreview &&
            worldTime==weatherLastTime,"private lens displays the draft and leaves the saved value and map clock intact");
    tr.world=&testWorld; view.rdflags=0; ri.Cvar_Set("st_wxPreviewKey","");
    ri.Cvar_Set("st_weatherSource","2"); ri.Cvar_Set("st_weatherType","6");
    ST_UpdateWeatherFrame(200000); ST_UpdateWeatherFrame(203200);
    const int hostPhase=ST_WeatherAnimationTime();
    stwx::Policy sharedPolicy; require(stwx::decode(stWeatherControl::hostPolicy->string,sharedPolicy),"host encodes local weather");
    sharedPolicy.start=0; stwx::encode(sharedPolicy,wire,sizeof(wire));
    ri.Cvar_Set("st_weatherSource","-1"); ri.Cvar_Set("r_stWeather","0"); ri.Cvar_Set("st_wxSharedFeed",wire);
    ri.Cvar_Set("st_wxSharedOffset","-9000"); ST_UpdateWeatherFrame(12200);
    require(R_LocalWeatherMode()==Snow && ST_WeatherAnimationTime()==hostPhase && hostPhase==3200,
            "an accepted invitation overrides legacy map mode and matches the controller's precipitation and cloud phase");
    std::cout<<"Rain, drying, puddles, snow retention/melting, late joins, clock rewind, shelter, 451 local footsteps, host restriction, reset, private lens and moving cloud volume passed.\n";
}
