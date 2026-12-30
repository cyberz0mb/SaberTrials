// Archived local display preferences. These do not enter player or server information.
#ifndef ST_FX_CONTROLS_H
#define ST_FX_CONTROLS_H

#define ST_TRAIL_CONTROLS(X) \
 X(Style,       st_trailStyle,       0,   0, 13) \
 X(Sync,        st_trailSync,        1,   0,  1) \
 X(PrimaryR,    st_trailPrimaryR,   64,   0,255) \
 X(PrimaryG,    st_trailPrimaryG,  176,   0,255) \
 X(PrimaryB,    st_trailPrimaryB,  255,   0,255) \
 X(SecondaryR,  st_trailSecondaryR,255,   0,255) \
 X(SecondaryG,  st_trailSecondaryG, 78,   0,255) \
 X(SecondaryB,  st_trailSecondaryB,220,   0,255) \
 X(Gradient,    st_trailGradient,   65,   0,100) \
 X(Length,      st_trailLength,    100,  25,200) \
 X(Width,       st_trailWidth,     100,   5,100) \
 X(Opacity,     st_trailOpacity,    80,   0,100) \
 X(Persistence, st_trailPersistence,75,  15,300) \
 X(Glow,        st_trailGlow,       60,   0,100) \
 X(Density,     st_trailDensity,    45,   0,100) \
 X(Speed,       st_trailSpeed,     100,  10,300) \
 X(Quality,     st_trailQuality,     2,   0,  3) \
 X(WaterFlow,   st_waterFlow,        1,   0,  2) \
 X(WaterColor,  st_waterColor,       0,   0,  8)

#define ST_BODY_CONTROLS(X) \
 X(Style,       st_disintegrateStyle,       0,   0, 10) \
 X(Duration,    st_disintegrateDuration, 1100, 250,3000) \
 X(Density,     st_disintegrateDensity,    55,   0,100) \
 X(Size,        st_disintegrateSize,      100,  25,225) \
 X(Glow,        st_disintegrateGlow,       55,   0,100) \
 X(Persistence, st_disintegratePersistence,480,  50,1500) \
 X(Environment, st_disintegrateEnvironment, 1,   0,  1) \
 X(Lights,      st_disintegrateLights,      1,   0,  1) \
 X(Quality,     st_disintegrateQuality,     2,   0,  3)

// Append-only style IDs are persisted in existing profiles.
#define ST_STYLE_FLAME 5
#define ST_STYLE_WATER 13

// RGB values are in the same 0..255 space as the trail vertices.
// Keep palette changes independent of the crystal and the other trail styles.
static inline void ST_WaterTint(int index,const float *blade,const float *custom,float *out) {
    static const unsigned char colors[][3]={
        {32,158,255},{30,68,255},{10,232,205},{158,52,255},
        {42,246,94},{255,162,28},{222,246,255}
    };
    for (int i=0;i<3;++i)
        out[i]=index==8 ? custom[i] : index==7 ? blade[i] : colors[index>=0 && index<7?index:0][i];
    if (index==7 && out[0]+out[1]+out[2]<1.f)
        for (int i=0;i<3;++i) out[i]=colors[6][i];
}
static inline void ST_FlameTint(float *rgb) {
    if (rgb[0]>2.f*rgb[1] && rgb[0]>2.f*rgb[2]) {
        rgb[1]=.235f*rgb[0]+.43f*rgb[1];
        rgb[2]*=.25f;
    }
}
#endif
