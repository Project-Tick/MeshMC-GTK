#version 150 core

in vec2 texCoord;
flat in int texID;
flat in int texTransparency;

out vec4 finalColor;

uniform sampler2D skinTexture;
uniform sampler2D capeTexture;
uniform int renderPass;

const float ALPHA_UNIT = 1.0 / 255.0;

const int PASS_OPAQUE = 1;
const int PASS_TRANSLUCENT = 2;

int coverageMask(float alpha, bool solid)
{
    if (solid)
        return PASS_OPAQUE | PASS_TRANSLUCENT;

    if (alpha < ALPHA_UNIT)
        return 0;

    return alpha > 1.0 - ALPHA_UNIT
        ? PASS_OPAQUE
        : PASS_TRANSLUCENT;
}

void main()
{
    vec4 pixel;

    if (texID == 0)
        pixel = texture(skinTexture, texCoord);
    else
        pixel = texture(capeTexture, texCoord);

    bool solid = texTransparency == 0;

    int activePass = renderPass == 0
        ? PASS_OPAQUE
        : PASS_TRANSLUCENT;

    if ((coverageMask(pixel.a, solid) & activePass) == 0)
        discard;

    if (solid)
    {
        if (pixel.a < ALPHA_UNIT)
            pixel.rgb = vec3(0.0);

        pixel.a = 1.0;
    }

    finalColor = pixel;
}
