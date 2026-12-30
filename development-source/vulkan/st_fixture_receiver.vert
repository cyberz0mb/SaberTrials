#version 450
#extension GL_GOOGLE_include_directive : require
#include "global.h"

layout(push_constant) uniform Transform { mat4 mvp; };
layout(location=0) in vec3 position;
layout(location=2) in vec2 uv;
layout(location=5) in vec3 normal;
layout(location=0) out vec3 worldPoint;
layout(location=1) out vec3 worldNormal;
layout(location=2) out vec2 materialUV;

#ifdef ST_MODEL
layout(set=VK_DESC_UNIFORM,binding=VK_DESC_UNIFORM_ENTITY_BINDING) uniform Entity {
    vkUniformEntity_t entity;
};
#endif
#ifdef USE_VBO_GHOUL2
layout(set=VK_DESC_UNIFORM,binding=VK_DESC_UNIFORM_BONES_BINDING) uniform Bones {
    vkUniformBones_t u_bones;
};
layout(location=8) in uvec4 bones;
layout(location=9) in vec4 weights;
#include "common/skinning.glsl"
#endif

void main() {
    vec3 p = position;
    vec3 n = normal;
#ifdef USE_VBO_GHOUL2
    mat4x3 skin = GetBoneMatrix(bones.x) * weights.x + GetBoneMatrix(bones.y) * weights.y
                + GetBoneMatrix(bones.z) * weights.z + GetBoneMatrix(bones.w) * weights.w;
    p = skin * vec4(position, 1.0);
    n = skin * vec4(normal, 0.0);
#endif
    gl_Position = mvp * vec4(p, 1.0);
#ifdef ST_MODEL
    worldPoint = (entity.modelMatrix * vec4(p, 1.0)).xyz;
    // The engine allows nonuniform entity axes. Transform normals by the
    // cofactor matrix and normalize after interpolation.
    mat3 a = mat3(entity.modelMatrix);
    mat3 cofactor = mat3(cross(a[1], a[2]), cross(a[2], a[0]), cross(a[0], a[1]));
    worldNormal = normalize(cofactor * n) * sign(dot(a[0], cofactor[0]));
#else
    worldPoint = p;
    worldNormal = n;
#endif
    materialUV = uv;
}
