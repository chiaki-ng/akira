#version 460
layout(local_size_x = 8, local_size_y = 8) in;
layout(binding = 4) uniform sampler2D motion;
layout(binding = 0, rg16f) uniform writeonly image2D settled;
void main()
{
    ivec2 cell = ivec2(gl_GlobalInvocationID.xy);
    ivec2 cells = imageSize(settled);
    if (any(greaterThanEqual(cell, cells)))
        return;
    vec4 near[9];
    for (int i = 0; i < 9; ++i)
        near[i] = texelFetch(motion, clamp(cell + ivec2(i % 3 - 1, i / 3 - 1), ivec2(0), cells - 1), 0);
    float least = 1e9;
    vec4 chosen = near[4];
    for (int i = 0; i < 9; ++i)
    {
        float apart = 0.0;
        for (int j = 0; j < 9; ++j)
            apart += distance(near[i].xy, near[j].xy);
        if (apart < least)
        {
            least = apart;
            chosen = near[i];
        }
    }
    imageStore(settled, cell, chosen);
}
