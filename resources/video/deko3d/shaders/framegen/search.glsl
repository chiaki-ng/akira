#version 460
layout(local_size_x = 8, local_size_y = 8) in;
layout(binding = 4) uniform sampler2D earlier;
layout(binding = 5) uniform sampler2D later;
layout(binding = 6) uniform sampler2D coarser;
layout(binding = 0, rg16f) uniform writeonly image2D motion;
layout(std140, binding = 3) uniform Level
{
    vec2 pictureSize;
    float spacing;
    float coarserScale;
    float reach;
    float smoothness;
    float hasCoarser;
};

const float hidden = 1.0;

float mismatch(vec2 centre, vec2 v)
{
    float sum = 0.0;
    float seen = 0.0;
    vec2 texel = 1.0 / pictureSize;
    for (int i = 0; i < 8; ++i)
    {
        int y = i / 2;
        int x = (i & 1) * 2 + (y & 1);
        vec2 p = centre + (vec2(x, y) - 1.5) * 2.0;
        vec2 from = (p - v * 0.5) * texel;
        vec2 to = (p + v * 0.5) * texel;
        if (clamp(from, 0.0, 1.0) == from && clamp(to, 0.0, 1.0) == to)
        {
            sum += abs(textureLod(earlier, from, 0.0).r - textureLod(later, to, 0.0).r);
            seen += 1.0;
        }
    }
    return seen < 4.0 ? hidden : sum / seen;
}

void main()
{
    ivec2 cell = ivec2(gl_GlobalInvocationID.xy);
    ivec2 cells = imageSize(motion);
    if (any(greaterThanEqual(cell, cells)))
        return;
    vec2 centre = (vec2(cell) + 0.5) * spacing;
    vec2 best = vec2(0.0);
    float bestCost = mismatch(centre, best);
    vec2 expected = vec2(0.0);
    if (hasCoarser > 0.5)
    {
        vec2 uv = (vec2(cell) + 0.5) / vec2(cells);
        ivec2 parents = textureSize(coarser, 0);
        ivec2 parent = ivec2(uv * vec2(parents));
        expected = textureLod(coarser, uv, 0.0).xy * coarserScale;
        for (int i = 0; i < 5; ++i)
        {
            ivec2 offset = i == 0 ? ivec2(0) : i == 1 ? ivec2(1, 0) : i == 2 ? ivec2(-1, 0) : i == 3 ? ivec2(0, 1) : ivec2(0, -1);
            vec2 v = texelFetch(coarser, clamp(parent + offset, ivec2(0), parents - 1), 0).xy * coarserScale;
            if (v == vec2(0.0) || v == best)
                continue;
            float cost = mismatch(centre, v) + smoothness * length(v - expected);
            if (cost < bestCost)
            {
                bestCost = cost;
                best = v;
            }
        }
    }
    vec2 start = best;
    int stride = hasCoarser > 0.5 ? 1 : 2;
    int r = int(reach);
    for (int y = -r; y <= r; y += stride)
        for (int x = -r; x <= r; x += stride)
        {
            if (x == 0 && y == 0)
                continue;
            vec2 v = start + vec2(x, y);
            float cost = mismatch(centre, v) + smoothness * length(v - expected);
            if (cost < bestCost)
            {
                bestCost = cost;
                best = v;
            }
        }
    if (stride > 1)
    {
        start = best;
        for (int i = 0; i < 9; ++i)
        {
            vec2 v = start + vec2(i % 3 - 1, i / 3 - 1);
            float cost = mismatch(centre, v) + smoothness * length(v - expected);
            if (cost < bestCost)
            {
                bestCost = cost;
                best = v;
            }
        }
    }
    if (hasCoarser > 0.5)
        for (int i = 0; i < 4; ++i)
        {
            vec2 v = best + (i == 0 ? vec2(0.5, 0.0) : i == 1 ? vec2(-0.5, 0.0) : i == 2 ? vec2(0.0, 0.5) : vec2(0.0, -0.5));
            float cost = mismatch(centre, v) + smoothness * length(v - expected);
            if (cost < bestCost)
            {
                bestCost = cost;
                best = v;
            }
        }
    imageStore(motion, cell, vec4(best, bestCost, 0.0));
}
