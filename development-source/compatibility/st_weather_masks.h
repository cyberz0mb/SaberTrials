// Small, filtered opacity maps for world-space precipitation. Native map weather
// uses additive blending, while the personal effects use straight alpha.
#pragma once
#include <cmath>

constexpr int STWeatherMaskSize = 64;

static bool ST_FillWeatherMask(const char *name, byte *rgba) {
    // Wet plate materials sample a constant position in this ramp for their
    // coverage, leaving RGB generation free to use the model's local lights.
    if (!Q_stricmp(name, "gfx/stweather/platefilm")) {
        for (int y = 0; y < STWeatherMaskSize; ++y) {
            for (int x = 0; x < STWeatherMaskSize; ++x) {
                const byte value = (byte)(160 * x / (STWeatherMaskSize - 1));
                byte *pixel = rgba + 4 * (y * STWeatherMaskSize + x);
                pixel[0] = pixel[1] = pixel[2] = value;
                pixel[3] = 255;
            }
        }
        return true;
    }
    const bool nativeDrop = !Q_stricmp(name, "gfx/stweather/native_drop");
    const bool nativeFlake = !Q_stricmp(name, "gfx/stweather/native_flake");
    const bool drop = nativeDrop || !Q_stricmp(name, "gfx/stweather/drop");
    const bool flake = nativeFlake || !Q_stricmp(name, "gfx/stweather/flake");
    const bool ring = !Q_stricmp(name, "gfx/stweather/ring");
    const bool halo = !Q_stricmp(name, "gfx/stweather/halo");
    const bool filament = !Q_stricmp(name, "gfx/stweather/filament");
    const bool mote = !Q_stricmp(name, "gfx/stweather/mote");
    const bool contact = !Q_stricmp(name, "gfx/stweather/suncontact");
    const bool sunDisc = !Q_stricmp(name, "gfx/stweather/sundisc");
    const bool puddle = !Q_stricmp(name, "gfx/stweather/puddle");
    const bool bed = !Q_stricmp(name, "gfx/stweather/snowbed");
    const bool windbed = !Q_stricmp(name,"gfx/stweather/windbed");
    const bool wallfilm = !Q_stricmp(name,"gfx/stweather/wallfilm");
    const bool foot = !Q_stricmp(name, "gfx/stweather/footprint");
    const bool pressure = !Q_stricmp(name,"gfx/stweather/pressureprint");
    const bool runoff = !Q_stricmp(name, "gfx/stweather/runoff");
    if (!drop && !flake && !ring && !halo && !filament && !mote && !contact && !sunDisc &&
        !puddle && !bed && !windbed && !wallfilm && !foot && !pressure && !runoff) return false;
    for (int y = 0; y < STWeatherMaskSize; ++y) {
        for (int x = 0; x < STWeatherMaskSize; ++x) {
            const float u = (2.f*x + 1.f) / STWeatherMaskSize - 1.f;
            const float v = (2.f*y + 1.f) / STWeatherMaskSize - 1.f;
            const float radius = std::sqrt(u*u + v*v);
            float opacity, light = 1.f;
            if (puddle) {
                float theta=std::atan2(v,u);
                float edge=.72f+.11f*std::sin(3.f*theta+.6f)+.07f*std::cos(5.f*theta);
                opacity=Com_Clamp(0.f,1.f,(edge-radius)*12.f);
                light=.89f+.11f*std::exp(-180.f*(radius-edge+.09f)*(radius-edge+.09f));
            } else if (windbed) {
                const float a=3.14159265f*u,b=3.14159265f*v;
                const float crest=std::sin(3*a+2*b+.79f*std::sin(2*b)+.52f*std::cos(a-3*b));
                const float grains=std::sin(17*a-13*b)*std::cos(14*b+2*a);
                const float detail=std::cos(6*a+9*b+.62f*std::sin(5*b));
                opacity=.88f+.09f*crest+.02f*detail;
                light=.90f+.054f*detail+.032f*grains+.014f*crest;
            } else if (wallfilm) {
                // Tile in both axes. Elongated rivulets slide vertically along
                // the receiver while their spacing follows the wall tangent.
                const float a=3.14159265f*u,b=3.14159265f*v;
                const float x=std::sin(4.f*a+.33f*std::sin(b)+.14f*std::sin(2*b+a));
                const float bead=.5f+.5f*std::cos(b+2*a);
                const float stream=std::exp(-22.f*x*x);
                opacity=.16f+stream*(.22f+.54f*bead*bead);
                light=.37f+.46f*bead*stream;
            } else if (bed) {
                // All terms repeat across both texture edges. Adjacent BSP
                // fragments therefore share a continuous world-space snow bed.
                const float a=3.14159265f*u, b=3.14159265f*v;
                float grain=std::sin(3*a+2*b+.4f*std::cos(4*b))*.48f+std::sin(9*a-7*b)*.32f+std::cos(15*b+12*a)*.20f;
                opacity=.90f+.032f*grain; light=.94f+.034f*grain;
            } else if (pressure) {
                // An asymmetric heel, narrow instep and wider forefoot. The
                // mirrored contact UVs distinguish the left and right foot.
                auto distance=[&](float cx,float cy,float rx,float ry) {
                    float dx=(u-cx)/rx, dy=(v-cy)/ry;
                    return std::sqrt(dx*dx+dy*dy)-1.f;
                };
                const float edge=std::min(distance(.09f,.33f,.60f,.50f),
                                 std::min(distance(-.16f,-.18f,.32f,.48f),distance(-.14f,-.54f,.43f,.27f)));
                const float lip=std::exp(-38.f*(edge-.045f)*(edge-.045f));
                const float sole=Com_Clamp(0.f,1.f,-4.8f*edge);
                const float tread=.5f+.5f*std::cos(26.f*v+5.f*std::fabs(u));
                opacity=Com_Clamp(0.f,1.f,.73f*sole+.66f*lip);
                light=Com_Clamp(0.f,1.f,.43f+.16f*tread*sole+.45f*lip+.06f*u);
            } else if (foot) {
                auto tread=[&](float x,float y,float w,float h) {
                    float a=(u-x)/w,b=(v-y)/h; return Com_Clamp(0.f,1.f,(1.f-a*a-b*b)*7.f);
                };
                float toe=tread(.10f,.34f,.72f,.54f),heel=tread(-.13f,-.54f,.51f,.27f);
                float groove=.70f+.30f*Com_Clamp(0.f,1.f,4.f*std::fabs(std::sin(16.f*v+3.f*u)));
                opacity=Q_max(toe,heel)*groove; light=.70f+.23f*groove;
            } else if (runoff) {
                float a=u-.17f*std::sin(6.f*v),b=u+.44f-.13f*std::sin(8.f*v+.4f);
                opacity=std::exp(-30.f*a*a)+.36f*std::exp(-56.f*b*b);
                opacity*=Com_Clamp(0.f,1.f,(1.f-std::fabs(v))*8.f);
                light=.79f+.17f*std::sin(5.f*v+u);
            } else if (sunDisc) {
                opacity = Com_Clamp(0.f,1.f,(.31f-radius)*32.f) + .51f*std::exp(-9.f*radius*radius);
            } else if (mote) {
                opacity = std::exp(-4.2f*(u*u+1.6f*v*v)) * Com_Clamp(0.f,1.f,(1.f-radius)*3.f);
            } else if (contact) {
                // Overlapping soft ellipses form one mask, avoiding dark seams at the joints.
                auto oval = [&](float x,float y,float w,float h) {
                    float a=(u-x)/w, b=(v-y)/h;
                    return Com_Clamp(0.f,1.f,(1.f-a*a-b*b)*3.f);
                };
                opacity = Q_max(oval(0.f,.58f,.35f,.28f),oval(0.f,.12f,.63f,.46f));
                opacity = Q_max(opacity,Q_max(oval(-.34f,-.52f,.25f,.42f),oval(.34f,-.52f,.25f,.42f)));
                opacity = Q_max(opacity,Q_max(oval(-.64f,.03f,.21f,.31f),oval(.64f,.03f,.21f,.31f)));
            } else if (drop) {
                const float t = (v + 1.f)*0.5f;
                const float width = 0.14f + 0.36f*t;
                const float taper = 4.f*t*(1.f-t);
                const float core = std::exp(-2.f*u*u/(width*width));
                const float head = std::exp(-20.f*(t-.71f)*(t-.71f));
                opacity = core * taper * (0.38f + 0.62f*head);
                light = 0.76f + 0.24f*head;
            } else if (filament) {
                const float cap=Com_Clamp(0.f,1.f,(1.f-std::fabs(v))*19.f);
                opacity=std::exp(-5.f*u*u)*cap*cap*(3.f-2.f*cap);
            } else if (halo) {
                // A luminous core inside a broader, much fainter scattering halo.
                const float r2 = u*u + v*v;
                opacity = .68f*std::exp(-8.f*r2) + .32f*std::exp(-3.2f*r2);
                const float end = Com_Clamp(0.f,1.f,(1.f-radius)*4.f);
                opacity *= end*end*(3.f-2.f*end);
            } else if (ring) {
                const float d = (radius - .73f) / .10f;
                opacity = std::exp(-d*d) * (0.78f + .18f*u);
            } else {
                // An irregular, soft ice cluster retains a silhouette as it tumbles.
                const float angle = std::atan2(v,u);
                const float edge = .69f + .10f*std::cos(5.f*angle+.7f) + .07f*std::cos(3.f*angle);
                const float t = Com_Clamp(0.f,1.f,(edge + .17f - radius)/.46f);
                opacity = t*t*(3.f-2.f*t);
                light = .76f + .22f*std::exp(-3.f*((u+.22f)*(u+.22f)+(v+.26f)*(v+.26f)));
            }
            // Both sampling paths must see a transparent border, also in mip levels.
            const float border = Com_Clamp(0.f,1.f,(1.f-Q_max(std::fabs(u),std::fabs(v)))*12.f);
            if (!bed && !windbed && !wallfilm) opacity *= border;
            if (nativeDrop || nativeFlake) light *= opacity;
            byte *pixel = rgba + 4*(y*STWeatherMaskSize+x);
            pixel[0] = pixel[1] = pixel[2] = (byte)(255.f*light+.5f);
            pixel[3] = (byte)(255.f*Com_Clamp(0.f,1.f,opacity)+.5f);
        }
    }
    return true;
}
