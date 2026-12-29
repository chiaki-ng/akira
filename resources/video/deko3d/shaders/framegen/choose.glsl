#version 460
layout(local_size_x = 8, local_size_y = 8) in;
layout(binding = 4) uniform sampler2D earlier;
layout(binding = 5) uniform sampler2D later;
layout(binding = 6) uniform sampler2D motion;
layout(binding = 0, rg16f) uniform writeonly image2D chosen;
const vec2 reach[9] = vec2[](vec2(0, 0), vec2(1.5, 0.5), vec2(-0.5, 1.5), vec2(-1.5, -0.5), vec2(0.5, -1.5), vec2(2.5, 2.5), vec2(-2.5, 2.5), vec2(-2.5, -2.5), vec2(2.5, -2.5));

void main()
{
    ivec2 at = ivec2(gl_GlobalInvocationID.xy);
    ivec2 size = imageSize(chosen);
    if (any(greaterThanEqual(at, size)))
        return;
    vec2 texel = 1.0 / vec2(size);
    vec2 p = vec2(at) + 0.5;
    ivec2 cells = textureSize(motion, 0);
    vec2 grid = p * texel * vec2(cells) - 0.5;
    ivec2 corner = ivec2(floor(grid));
    ivec2 last = cells - 1;
    vec2 first = texelFetch(motion, clamp(corner, ivec2(0), last), 0).xy;
    vec2 right = texelFetch(motion, clamp(corner + ivec2(1, 0), ivec2(0), last), 0).xy;
    vec2 below = texelFetch(motion, clamp(corner + ivec2(0, 1), ivec2(0), last), 0).xy;
    vec2 across = texelFetch(motion, clamp(corner + ivec2(1, 1), ivec2(0), last), 0).xy;
    bool uniformMotion = right == first && below == first && across == first;
    if (uniformMotion && first == vec2(0.0))
    {
        imageStore(chosen, at, vec4(0.0));
        return;
    }
    vec2 best = vec2(0.0);
    float least = 1e9;
    for (int i = uniformMotion ? 4 : 0; i < 6; ++i)
    {
        vec2 v = i == 4 ? vec2(0.0) : i == 0 ? first : i == 1 ? right : i == 2 ? below : i == 3 ? across : uniformMotion ? first : textureLod(motion, p * texel, 0.0).xy;
        if (i > 0 && i < 4 && v == first)
            continue;
        float cost = 0.0;
        float seen = 0.0;
        for (int k = 0; k < 9; ++k)
        {
            vec2 o = reach[k];
            vec2 from = (p + o - v * 0.5) * texel;
            vec2 to = (p + o + v * 0.5) * texel;
            if (clamp(from, 0.0, 1.0) == from && clamp(to, 0.0, 1.0) == to)
            {
                cost += abs(textureLod(earlier, from, 0.0).r - textureLod(later, to, 0.0).r);
                seen += 1.0;
            }
        }
        cost = (seen < 5.0 ? 1.0 : cost / seen) + (i == 5 ? -0.002 : 0.0);
        if (cost < least)
        {
            least = cost;
            best = v;
        }
    }
    imageStore(chosen, at, vec4(best, least, 0.0));
}
