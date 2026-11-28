#version 150 core

// vertex shader

in vec3 position;
in vec2 texcoords;
in float texnr;
in float transparency;

out vec2 texCoord;
flat out int texID;
flat out int texTransparency;

uniform mat4 worldToView;

void main() {
    gl_Position = worldToView * vec4(position, 1.0);
    texCoord = texcoords;
    texID = int(texnr + 0.5);
    texTransparency = int(transparency + 0.5);
}
