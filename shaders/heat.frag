#version 440
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 result;
layout(std140, binding = 0) uniform Parameters {
    mat4 matrix;
    vec4 scale; // opacity, plot mode, dB floor, 1 / dB span
    vec4 axis;  // Hz range, logarithmic axis, 1 / log2(1+Nyquist/40)
    vec4 crop;
} u;
layout(binding = 1) uniform sampler2D signalMap;
layout(binding = 2) uniform sampler2D paletteMap;
layout(binding = 3) uniform sampler2D timeMap;
void main() {
    float value;
    if (u.scale.y == 1.0) {
        // FFT history is a circular texture. Time lookup preserves real
        // timestamps across jitter, pauses and changes of refresh rate.
        float age = texture(timeMap, vec2(uv.x, 0.5)).r;
        float v = 1.0 - uv.y;
        float hz = u.axis.z > 0.5
                 ? u.axis.x * pow(u.axis.y / u.axis.x, v)
                 : mix(u.axis.x, u.axis.y, v);
        float bin = log2(1.0 + hz / 40.0) * u.axis.w;
        vec2 coord = vec2((0.5 + 767.0 * bin)/768.0, age);
        float db = texture(signalMap, coord).r * 204.0 - 180.0;
        value = age > 0.0 ? (db - u.scale.z) * u.scale.w : 0.0;
    } else {
        float t = mix(u.crop.x, u.crop.y, uv.x);
        float sampleLevel = texture(signalMap, vec2(t, mix(u.crop.z, u.crop.w, uv.y))).r;
        value = u.scale.y > 1.5 ? sampleLevel :
                (sampleLevel * 144.0 - 144.0 - u.scale.z) * u.scale.w;
    }
    float colorIndex = (0.5 + 255.0 * clamp(value, 0.0, 1.0)) / 256.0;
    result = vec4(texture(paletteMap, vec2(colorIndex, 0.5)).rgb, 1.0) * u.scale.x;
}
