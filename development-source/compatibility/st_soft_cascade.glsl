// Native Rend2 comparison textures contain both opaque world and animated model casters.
// All offsets are in light space. Camera motion never rotates the reconstruction kernel.
float ST_CascadeVisibility(mat4 lightMatrix, float layer, vec3 point, vec3 dx, vec3 dy,
                           out float edge) {
    vec3 projected = (lightMatrix * vec4(point, 1.0)).xyz * 0.5 + 0.5;
    edge = max(max(abs(projected.x - 0.5), abs(projected.y - 0.5)), abs(projected.z - 0.5));
    if (edge >= 0.495) return 1.0;

    float texel = 1.0 / float(r_shadowMapSize);
    vec3 sx = mat3(lightMatrix) * dx * 0.5;
    vec3 sy = mat3(lightMatrix) * dy * 0.5;
    float determinant = sx.x * sy.y - sx.y * sy.x;
    vec2 plane = vec2(0.0);
    if (abs(determinant) > 1e-14)
        plane = vec2(sx.z * sy.y - sy.z * sx.y, sx.x * sy.z - sy.x * sx.z) / determinant;

    float depthPerUnit = 0.5 * length(vec3(lightMatrix[0].z, lightMatrix[1].z, lightMatrix[2].z));
    float uvPerUnit = 0.5 * length(vec3(lightMatrix[0].x, lightMatrix[1].x, lightMatrix[2].x));
    // Allow for interpolation of the four hardware comparison texels and D16 quantization.
    float margin = 1.5 / 65535.0 + 0.48 * texel * min(dot(abs(plane), vec2(1.0)), 5.0);
    float depth = projected.z - margin;
    vec2 probe = vec2(max(texel, 1.4 * uvPerUnit), 0.0);
    float distantBlocker = 0.0;
    for (int i = 0; i < 4; ++i) {
        float receiver = depth + dot(plane, probe);
        vec3 coord = vec3(projected.xy + probe, layer);
        // Two separation thresholds use the existing depth-comparison sampler. A near
        // caster drops out before either threshold, leaving a narrow contact edge.
        distantBlocker += 1.0 - texture(u_ShadowMap, vec4(coord, receiver - 30.0 * depthPerUnit));
        distantBlocker += 1.0 - texture(u_ShadowMap, vec4(coord, receiver - 115.0 * depthPerUnit));
        probe = vec2(-probe.y, probe.x);
    }
    float radius = clamp(max(1.1 * texel, (0.72 + distantBlocker * 0.65) * uvPerUnit),
                         texel, 5.0 * texel);
    float visibility = 0.0;
    for (int y = -1; y <= 1; ++y) for (int x = -1; x <= 1; ++x) {
        vec2 offset = vec2(x, y) * radius * mix(0.0, 1.45, u_STShadowSoftness);
        float weight = float((2 - abs(x)) * (2 - abs(y)));
        visibility += weight * texture(u_ShadowMap, vec4(projected.xy + offset, layer,
                                                         depth + dot(plane, offset)));
    }
    return visibility * (1.0 / 16.0);
}

float ST_SoftSun(vec3 point, vec3 viewDir) {
    vec3 dx = dFdx(point), dy = dFdy(point);
    float edge, result = ST_CascadeVisibility(u_ShadowMvp, 0.0, point, dx, dy, edge);
    if (edge < 0.44) return result;
    float transition = smoothstep(0.44, 0.495, edge);
    float middle = ST_CascadeVisibility(u_ShadowMvp2, 1.0, point, dx, dy, edge);
    if (edge >= 0.44) {
        float farWeight = smoothstep(0.44, 0.495, edge);
        float far = ST_CascadeVisibility(u_ShadowMvp3, 2.0, point, dx, dy, edge);
        far = mix(far, 1.0, max(smoothstep(0.46, 0.495, edge),
                                 smoothstep(0.9, 1.0, length(viewDir) / r_shadowCascadeZFar)));
        middle = mix(middle, far, farWeight);
    }
    return mix(result, middle, transition);
}
