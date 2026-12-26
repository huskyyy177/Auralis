#version 440
layout(location = 0) in vec4 position;
layout(location = 1) in vec2 texCoord;
layout(location = 0) out vec2 uv;
layout(std140, binding = 0) uniform Parameters {
    mat4 matrix;
    vec4 scale;
    vec4 axis;
    vec4 crop;
} u;
void main() {
    uv = texCoord;
    gl_Position = u.matrix * position;
}
