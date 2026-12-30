#version 450
layout(set=0,binding=0) uniform sampler2D scene;
layout(location=0) in vec2 frag_tex_coord;
layout(location=0) out vec4 out_color;
layout(constant_id=0) const float gamma=1.0;
layout(constant_id=1) const float overbright=1.0;
layout(constant_id=2) const float greyscale=0.0;
layout(constant_id=11) const int outputMode=1;
layout(constant_id=12) const float paperWhite=160.0;
layout(constant_id=13) const float peakNits=400.0;

vec3 toLinear(vec3 s) {
    return mix(pow((s+0.055)/1.055,vec3(2.4)),s/12.92,lessThanEqual(s,vec3(0.04045)));
}
vec3 toPQ(vec3 nits) {
    vec3 p=pow(clamp(nits/10000.0,0.0,1.0),vec3(2610.0/16384.0));
    return pow((3424.0/4096.0+2413.0/128.0*p)/(1.0+2392.0/128.0*p),vec3(2523.0/32.0));
}
void main() {
    vec3 encoded=clamp(texture(scene,frag_tex_coord).rgb,0.0,64.0);
    encoded=mix(encoded,vec3(dot(encoded,vec3(.2126,.7152,.0722))),greyscale);
    vec3 linear=toLinear(pow(encoded,vec3(gamma))*overbright);
    float white=min(paperWhite,peakNits*0.85);
    float brightest=max(max(linear.r,linear.g),linear.b);
    // Preserve authored midtones and hue. Roll additive light into display headroom.
    if (brightest>1.0) {
        float room=peakNits/white-1.0;
        linear *= (1.0+room*(1.0-exp(-(brightest-1.0)/room)))/brightest;
    }
    vec3 nits=linear*white;
    if (outputMode==2) {
        // Linear Rec.709 to linear Rec.2020, then ST 2084 absolute luminance.
        const mat3 to2020=mat3(.627404,.069097,.016392,
                               .329283,.919540,.088013,
                               .043313,.011363,.895595);
        out_color=vec4(toPQ(to2020*nits),1.0);
    } else {
        out_color=vec4(nits/80.0,1.0);
    }
}
