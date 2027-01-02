#version 460
layout(local_size_x = 8, local_size_y = 8) in;
layout(binding = 4) uniform sampler2D source;
layout(binding = 0, r8) uniform writeonly image2D smaller;
void main()
{
    ivec2 at = ivec2(gl_GlobalInvocationID.xy);
    ivec2 size = imageSize(smaller);
    if (any(greaterThanEqual(at, size)))
        return;
    imageStore(smaller, at, vec4(textureLod(source, (vec2(at) + 0.5) / vec2(size), 0.0).r));
}
