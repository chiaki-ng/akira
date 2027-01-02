#version 460
layout(local_size_x = 8, local_size_y = 8) in;
layout(binding = 4) uniform sampler2D earlier;
layout(binding = 5) uniform sampler2D later;
layout(binding = 6) uniform sampler2D chosen;
#ifdef CHROMA
layout(binding = 0, rg8) uniform writeonly image2D between;
#else
layout(binding = 0, r8) uniform writeonly image2D between;
#endif

const float reach = 4.0;
const float disagreement = 1.0;

layout(std140, binding = 3) uniform Moment
{
    float along;
};

vec4 joined(vec2 uv, vec2 v)
{
    vec2 from = uv - v * along;
    vec2 to = uv + v * (1.0 - along);
    vec4 a = textureLod(earlier, from, 0.0);
    vec4 b = textureLod(later, to, 0.0);
    bool lostA = clamp(from, 0.0, 1.0) != from;
    bool lostB = clamp(to, 0.0, 1.0) != to;
    return lostA && !lostB ? b : lostB && !lostA ? a : mix(a, b, along);
}

void main()
{
    ivec2 at = ivec2(gl_GlobalInvocationID.xy);
    ivec2 size = imageSize(between);
    if (any(greaterThanEqual(at, size)))
        return;
    vec2 uv = (vec2(at) + 0.5) / vec2(size);
    vec2 texel = 1.0 / vec2(textureSize(chosen, 0));
    vec2 here = textureLod(chosen, uv, 0.0).xy;
    vec2 right = textureLod(chosen, uv + vec2(reach, 0.0) * texel, 0.0).xy;
    vec2 left = textureLod(chosen, uv - vec2(reach, 0.0) * texel, 0.0).xy;
    vec2 below = textureLod(chosen, uv + vec2(0.0, reach) * texel, 0.0).xy;
    vec2 above = textureLod(chosen, uv - vec2(0.0, reach) * texel, 0.0).xy;
    float apart = max(max(distance(right, here), distance(left, here)), max(distance(below, here), distance(above, here)));
    vec4 made = joined(uv, here * texel);
    if (apart > disagreement)
        made = (made * 2.0 + joined(uv, right * texel) + joined(uv, left * texel) + joined(uv, below * texel)
            + joined(uv, above * texel)) / 6.0;
    imageStore(between, at, made);
}
