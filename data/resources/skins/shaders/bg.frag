#version 150 core

out vec4 finalColor;

uniform vec3 baseColor;
uniform vec3 alternateColor;
uniform float fDevicePixelSize;

void main()
{
    float fieldSize = fDevicePixelSize * 25.0;
    finalColor = vec4(
        (int(floor(gl_FragCoord.x / fieldSize) +
             floor(gl_FragCoord.y / fieldSize)) & 1) == 0
            ? baseColor
            : alternateColor,
        1.0
    );
}
