#version 450
layout(set = 0, binding = 0) uniform sampler2D scene;
layout(location = 0) in vec2 texcoord;
layout(location = 0) out vec4 glow;
layout(constant_id = 3) const float threshold = .65;
layout(constant_id = 5) const int extractMode = 0;
layout(constant_id = 6) const int modulate = 0;

void main() {
    vec3 color = texture(scene, texcoord).rgb;
    float luma = dot(color, vec3(.2126, .7152, .0722));
    float brightness = max(color.r, max(color.g, color.b));
    if (extractMode == 1) brightness = dot(color, vec3(1.0 / 3.0));
    if (extractMode == 2) brightness = luma;

    // Pass only the energy above the selected threshold, with a continuous
    // quadratic transition. Fine plaster and sky gradients cross it smoothly.
    float knee = max(.01, threshold * .2);
    float shoulder = clamp(brightness - threshold + knee, 0.0, 2.0 * knee);
    float excess = max(brightness - threshold, shoulder * shoulder / (4.0 * knee));
    if (modulate == 1) color *= color;
    else if (modulate != 0) color *= luma;
    glow = vec4(color * (excess / max(brightness, .0001)), 1.0);
}
