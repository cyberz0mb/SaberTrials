// Compare the direct ray and a small disk around it. Reproject each tap into
// its own cube face so a silhouette stays continuous across an atlas seam.
#if defined(USE_DSHADOWS)
float ST_FixtureVisibility(Light light, float slot, vec3 L, float distanceToLight, vec3 geometricNormal)
{
    if (slot < 0.0 || distanceToLight <= 1.0)
        return 1.0;
    float incidence = clamp(dot(geometricNormal, L), 0.0, 1.0);
    float bias = 0.23 + (1.0 - incidence) * (0.48 + .003 * distanceToLight);
    float receiver = max(1.0, distanceToLight - bias);
    float penumbra = mix(.0018, .009, clamp(distanceToLight / light.radius, 0.0, 1.0));
    if (u_STFixtureSoftness >= 0.0) {
        // Probe the center ray behind the receiver. A touching caster drops
        // out before the first probe and keeps its narrow contact edge.
        vec3 probeUV = sampleCube(L);
        probeUV.z += 6.0 * slot;
        float nearby = max(1.0, receiver - 3.0);
        float distant = max(1.0, receiver - 18.0);
        float blockers = (1.0 - texture(u_ShadowMap2, vec4(probeUV, getLightDepth(L * nearby, light.radius)))) +
                         (1.0 - texture(u_ShadowMap2, vec4(probeUV, getLightDepth(L * distant, light.radius))));
        penumbra *= u_STFixtureSoftness * (0.65 + 0.8 * blockers);
    }
    vec3 axis = abs(L.z) < .85 ? vec3(0.0, 0.0, 1.0) : vec3(0.0, 1.0, 0.0);
    vec3 tangent = normalize(cross(axis, L));
    vec3 bitangent = cross(L, tangent);
    const vec2 disk[9] = vec2[9](vec2(0.0), vec2(.94, .20), vec2(-.94, -.20),
        vec2(-.24, .91), vec2(.24, -.91), vec2(.54, .57), vec2(-.54, -.57),
        vec2(-.55, .49), vec2(.55, -.49));
    float visibility = 0.0;
    for (int tap = 0; tap < 9; ++tap) {
        vec3 ray = normalize(L + penumbra * (disk[tap].x * tangent + disk[tap].y * bitangent));
        vec3 uv = sampleCube(ray);
        uv.z += 6.0 * slot;
        float depth = getLightDepth(ray * receiver, light.radius) - 1.25 / 65535.0;
        visibility += texture(u_ShadowMap2, vec4(uv, depth));
    }
    return visibility / 9.0;
}
#endif

float ST_FixtureAttenuation(Light light, vec4 fixture, vec3 L, float distanceSquared, vec3 geometricNormal)
{
    float x = distanceSquared / (light.radius * light.radius);
    if (x >= 1.0)
        return 0.0;
    float weight = ST_SaberFalloff(x);
    // A wall-mounted diffuser also shines sideways across its mounting wall.
    // Keep the back of the housing dark while leaving room for grazing spill.
    if (dot(fixture.xyz, fixture.xyz) > .25)
        weight *= smoothstep(-.55, .35, dot(fixture.xyz, -L));
#if defined(USE_DSHADOWS)
    if (weight > .0005)
        weight *= ST_FixtureVisibility(light, fixture.w, L, sqrt(distanceSquared), geometricNormal);
#endif
    return weight;
}

vec3 ST_FixtureDiffuse(float NL, vec3 diffuse)
{
    // A small indirect term keeps a local color cue on faces turned away from
    // the lamp. The direct and wrapped terms share the same geometric visibility.
    return diffuse * (NL + (1.0 - NL) * .09 * u_STFixtureIndirect);
}

#if defined(USE_LIGHT) && defined(USE_FAST_LIGHT)
vec3 ST_FastFixtureContribution(vec3 position, vec3 normal, vec3 diffuse)
{
    vec3 result = vec3(0.0);
    for (int i = 0; i < u_NumLights; ++i) {
        Light light = u_Lights[i];
        if ((u_LightMask & (1 << i)) == 0 || light.origin.w < 2.5)
            continue;
        vec3 toLight = light.origin.xyz - position;
        float distanceSquared = max(dot(toLight, toLight), .0001);
        vec3 L = toLight * inversesqrt(distanceSquared);
        float NL = max(0.0, dot(normal, L));
        result += light.color * ST_FixtureDiffuse(NL, diffuse) *
            ST_FixtureAttenuation(light, u_STFixtureData[i], L, distanceSquared, normal);
    }
    return result;
}
#endif
