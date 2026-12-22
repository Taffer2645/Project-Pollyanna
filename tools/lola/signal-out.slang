#version 450
// Project Pollyanna: Lola Retro's decoded signal as a flat picture (Video
// signal without the CRT filter). The decoder's output is the TV's R'G'B',
// ready to show.

#include "../../third_party/lola-retro/shaders/common.inc"

#pragma stage vertex
layout(location = 0) in vec4 Position;
layout(location = 1) in vec2 TexCoord;
layout(location = 0) out vec2 vTexCoord;

void main()
{
    gl_Position = global.MVP * Position;
    vTexCoord = TexCoord;
}

#pragma stage fragment
layout(location = 0) in vec2 vTexCoord;
layout(location = 0) out vec4 FragColor;
layout(set = 0, binding = 2) uniform sampler2D Source;

void main()
{
    FragColor = vec4(clamp(textureLod(Source, vTexCoord, 0.0).rgb, 0.0, 1.0), 1.0);
}
