#include "Colors.h"

#include <math.h>

typedef struct
{
    double hue, saturation, lightness;
} HslColor;

static double linear(double component)
{
    return component <= 0.03928 ? component / 12.92 : pow((component + 0.055) / 1.055, 2.4);
}

static double interpolate(double from, double to, double amount)
{
    return from + (to - from) * amount;
}

/* Preserve the channel precision used by existing launcher themes. */
static double round_channel(double channel)
{
    return round(channel * 65535.0) / 65535.0;
}

static HslColor to_hsl(MeshColor color)
{
    const double high = fmax(color.red, fmax(color.green, color.blue));
    const double low = fmin(color.red, fmin(color.green, color.blue));
    const double chroma = high - low;
    const double lightness = (high + low) / 2.0;
    HslColor hsl = {0.0, 0.0, round_channel(lightness)};
    if (chroma == 0.0)
        return hsl;

    const double range = lightness <= 0.5 ? high + low : (1.0 - high) + (1.0 - low);
    hsl.saturation = round_channel(fmin(chroma / range, 1.0));
    if (high == color.red)
        hsl.hue = (color.green - color.blue) / chroma;
    else if (high == color.green)
        hsl.hue = (color.blue - color.red) / chroma + 2.0;
    else
        hsl.hue = (color.red - color.green) / chroma + 4.0;
    if (hsl.hue < 0.0)
        hsl.hue += 6.0;
    hsl.hue = round(hsl.hue * 6000.0) / 6000.0;
    return hsl;
}

static double hsl_channel(HslColor hsl, double offset)
{
    const double position = fmod(offset + 2.0 * hsl.hue, 12.0);
    const double amplitude = hsl.saturation * fmin(hsl.lightness, 1.0 - hsl.lightness);
    const double channel = hsl.lightness - amplitude * fmax(-1.0, fmin(fmin(position - 3.0, 9.0 - position), 1.0));
    return round_channel(fmax(0.0, fmin(channel, 1.0)));
}

static MeshColor from_hsl(HslColor hsl, double alpha)
{
    hsl.lightness = round_channel(hsl.lightness);
    return (MeshColor){hsl_channel(hsl, 0.0), hsl_channel(hsl, 8.0), hsl_channel(hsl, 4.0), alpha};
}

double mesh_color_luminance(MeshColor color)
{
    return 0.2126 * linear(color.red) + 0.7152 * linear(color.green) + 0.0722 * linear(color.blue);
}

double mesh_color_contrast_ratio(MeshColor a, MeshColor b)
{
    const double la = mesh_color_luminance(a);
    const double lb = mesh_color_luminance(b);
    return (fmax(la, lb) + 0.05) / (fmin(la, lb) + 0.05);
}

gboolean mesh_color_is_dark(MeshColor color)
{
    /* Black and white text have equal contrast at this luminance. */
    return mesh_color_luminance(color) < sqrt(1.05 * 0.05) - 0.05;
}

MeshColor mesh_color_mix(MeshColor a, MeshColor b, double amount)
{
    if (!(amount > 0.0))
        return a;
    if (amount >= 1.0)
        return b;
    return (MeshColor){
        interpolate(a.red, b.red, amount),
        interpolate(a.green, b.green, amount),
        interpolate(a.blue, b.blue, amount),
        interpolate(a.alpha, b.alpha, amount),
    };
}

MeshColor mesh_color_in_hue_of(MeshColor background, double lightness)
{
    HslColor hsl = to_hsl(background);
    hsl.lightness = fmax(0.0, fmin(lightness, 1.0));
    return from_hsl(hsl, 1.0);
}

MeshColor mesh_color_disabled(MeshColor color, MeshColor background, double amount)
{
    const double lightness = interpolate(to_hsl(color).lightness, to_hsl(background).lightness, amount);
    return mesh_color_in_hue_of(background, lightness);
}

MeshColor mesh_color_readable(MeshColor color, MeshColor background, double min_contrast)
{
    if (mesh_color_contrast_ratio(color, background) >= min_contrast)
        return color;

    HslColor hsl = to_hsl(color);
    double original = hsl.lightness;
    double readable = mesh_color_is_dark(background) ? 1.0 : 0.0;
    hsl.lightness = readable;
    if (mesh_color_contrast_ratio(from_hsl(hsl, color.alpha), background) < min_contrast)
        return from_hsl(hsl, color.alpha);

    /* With hue and saturation fixed, luminance increases with lightness. */
    for (int i = 0; i < 16; ++i)
    {
        hsl.lightness = (original + readable) / 2.0;
        if (mesh_color_contrast_ratio(from_hsl(hsl, color.alpha), background) >= min_contrast)
            readable = hsl.lightness;
        else
            original = hsl.lightness;
    }
    hsl.lightness = readable;
    return from_hsl(hsl, color.alpha);
}

MeshAccent mesh_accent_from_color(MeshColor color)
{
    const MeshColor white = {1.0, 1.0, 1.0, 1.0};
    const MeshColor black = {0.0, 0.0, 0.0, 1.0};
    return (MeshAccent){
        .light3 = mesh_color_mix(color, white, 0.7),
        .light2 = mesh_color_mix(color, white, 0.5),
        .light1 = mesh_color_mix(color, white, 0.25),
        .color = color,
        .dark1 = mesh_color_mix(color, black, 0.2),
        .dark2 = mesh_color_mix(color, black, 0.4),
        .dark3 = mesh_color_mix(color, black, 0.6),
    };
}
