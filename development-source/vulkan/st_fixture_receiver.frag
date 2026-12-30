#version 450
layout(location=0) in vec3 worldPoint;
layout(location=1) in vec3 worldNormal;
layout(location=2) in vec2 materialUV;
layout(set=1,binding=0) uniform sampler2D diffuseMap;
layout(set=2,binding=0) uniform sampler2D staticDepth;
layout(set=3,binding=0) uniform sampler2D movingDepth;
layout(push_constant) uniform Fixture {
    layout(offset=64) vec4 positionRadius;
    vec4 colorShadows; // 0: none, 1: BSP, 2: BSP and animated meshes
    vec4 direction;
    vec4 material; // indirect strength, alpha test, benchmark lamp softness
} lamp;
layout(location=0) out vec4 contribution;

float shadowVisibility(sampler2D map, vec3 delta, vec3 normal, int axis, float facing) {
    float depth = abs(delta[axis]);
    int next = (axis + 1) % 3, last = (axis + 2) % 3;
    int face = 2 * axis + int(delta[axis] < 0.0);
    int size = textureSize(map, 0).x / 4;
    ivec2 tile = ivec2(face % 4, face / 4) * size;
    vec2 pixel = (vec2(delta[next], delta[last]) * (0.5 / depth) + 0.5) * float(size) - 0.5;
    ivec2 base = ivec2(floor(pixel));
    vec2 fraction = fract(pixel);
    vec2 weights[2] = vec2[2](1.0 - fraction, fraction);
    float visible = 0.0;
    float texelWidth = 2.0 * depth / float(size);
    float bias = 0.55 + texelWidth * mix(0.34, 0.07, facing);
    if (lamp.material.z > 0.0) {
        float broadened = 0.0, totalWeight = 0.0, blockerGap = 0.0, blockerWeight = 0.0;
        for (int y = -1; y <= 2; ++y) for (int x = -1; x <= 2; ++x) {
            ivec2 at = base + ivec2(x,y);
            vec2 offset = vec2(x,y) - fraction;
            vec3 ray;
            ray[axis] = sign(delta[axis]);
            ray[next] = (float(at.x) + 0.5) * (2.0 / float(size)) - 1.0;
            ray[last] = (float(at.y) + 0.5) * (2.0 / float(size)) - 1.0;
            int tapAxis = axis;
            ivec2 tapTile = tile;
            if (any(lessThan(at, ivec2(0))) || any(greaterThanEqual(at, ivec2(size)))) {
                // Crossing a cube seam must read the neighboring face's depth.
                vec3 a = abs(ray);
                tapAxis = a.x >= a.y && a.x >= a.z ? 0 : (a.y >= a.z ? 1 : 2);
                ray /= a[tapAxis];
                int tapFace = 2 * tapAxis + int(ray[tapAxis] < 0.0);
                tapTile = ivec2(tapFace % 4, tapFace / 4) * size;
                vec2 uv = vec2(ray[(tapAxis+1)%3], ray[(tapAxis+2)%3]) * 0.5 + 0.5;
                at = clamp(ivec2(uv * float(size)), ivec2(0), ivec2(size-1));
            }
            vec2 packed = texelFetch(map, tapTile + at, 0).rg;
            float blocker = dot(packed, vec2(65280.0,255.0)) * (lamp.positionRadius.w / 65535.0);
            float rayDepth = abs(delta[tapAxis]);
            float nd = dot(normal, ray);
            float correction = abs(nd) > 0.005 ? dot(normal, delta) / nd - rayDepth : 0.0;
            float gap = rayDepth + clamp(correction, -4.0*texelWidth, 4.0*texelWidth) - bias - blocker;
            float occluded = step(0.001, gap);
            vec2 tent = max(vec2(0.0), vec2(1.0)-abs(offset));
            float weight = max(0.0, 1.0 - dot(offset,offset)*0.17);
            weight *= weight;
            visible += tent.x * tent.y * (1.0-occluded);
            broadened += weight * (1.0-occluded);
            totalWeight += weight;
            blockerGap += weight * max(0.0,gap);
            blockerWeight += weight * occluded;
        }
        // Distant obstructions subtend a larger fraction of an area fixture.
        // Geometry in contact with the receiving surface keeps a narrow edge.
        float separation = blockerGap / max(blockerWeight,0.0001);
        float soften = smoothstep(0.8,12.0,separation / max(texelWidth,0.01));
        return mix(visible,broadened/totalWeight,lamp.material.z*soften);
    }
    for (int y = 0; y < 2; ++y) for (int x = 0; x < 2; ++x) {
        ivec2 at = clamp(base + ivec2(x,y), ivec2(0), ivec2(size-1));
        vec2 packed = texelFetch(map, tile + at, 0).rg;
        float blocker = dot(packed, vec2(65280.0,255.0)) * (lamp.positionRadius.w / 65535.0);
        vec2 ray = ((vec2(at) + 0.5) / float(size)) * 2.0 - 1.0;
        float nd = normal[axis] * sign(delta[axis]) + normal[next] * ray.x + normal[last] * ray.y;
        float correction = abs(nd) > 0.005 ? dot(normal, delta) / nd - depth : 0.0;
        float receiver = depth + clamp(correction, -2.0 * texelWidth, 2.0 * texelWidth);
        visible += weights[x].x * weights[y].y * step(receiver - bias, blocker);
    }
    return visible;
}

void main() {
    vec3 delta = worldPoint - lamp.positionRadius.xyz;
    float d2 = dot(delta, delta), radius = lamp.positionRadius.w;
    float q2 = d2 / (radius * radius);
    if (q2 >= 1.0) discard;
    float d = sqrt(max(d2, 0.0001));
    vec3 away = delta / d, n = normalize(worldNormal);
    float cosine = dot(n, -away);
    // A finite luminous panel also reaches plaster near its mounting plane.
    float spread = 0.12 * radius / (d + 0.12 * radius);
    float direct = max(cosine + spread, 0.0) / (1.0 + spread);
    float diffuse = direct + 0.06 * lamp.material.x * (1.0 - direct);
    float beam = dot(lamp.direction.xyz, lamp.direction.xyz) < 0.25 ? 1.0 :
                 smoothstep(-0.48, 0.39, dot(away, lamp.direction.xyz));
    float edge = 1.0 - q2;
    float light = 1.52 * diffuse * beam * edge * edge / (1.0 + 1.7 * q2);
    if (lamp.material.w > 0.5) {
        // A diffuse wall patch emits into its outward hemisphere. Its finite
        // area keeps the near field broad; coplanar points receive no bounce.
        float outward = max(dot(away,lamp.direction.xyz),0.0);
        light = 2.15 * max(cosine,0.0) * sqrt(outward) * edge * edge / (1.0 + q2);
    }
    if (light <= 0.0002) discard;
    if (lamp.colorShadows.w >= 1.0 && d > 1.1) {
        vec3 a = abs(delta);
        int axis = a.x >= a.y && a.x >= a.z ? 0 : (a.y >= a.z ? 1 : 2);
        float facing = clamp(cosine, 0.0, 1.0);
        light *= shadowVisibility(staticDepth, delta, n, axis, facing);
        if (lamp.colorShadows.w >= 2.0 && light > 0.0)
            light *= shadowVisibility(movingDepth, delta, n, axis, facing);
    }
    vec4 albedo = texture(diffuseMap, materialUV);
    int test = int(lamp.material.y);
    if ((test == 1 && albedo.a <= 0.0) || (test == 2 && albedo.a >= 0.5) ||
        (test == 3 && albedo.a < 0.5) || (test == 4 && albedo.a < 0.75)) discard;
    contribution = vec4(albedo.rgb * lamp.colorShadows.rgb * light, 0.0);
}
