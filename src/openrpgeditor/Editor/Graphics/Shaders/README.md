# Sprite shaders

`sprite.vert` and `sprite.frag` are the shaders used by `Renderer` for every textured or
solid-colored quad the editor draws. `SpriteShaders.hpp` contains them as SPIR-V, which
`Renderer` hands to SDL_shadercross at startup to get a shader for whichever SDL_GPU driver
is in use (MSL on Metal, DXBC on Direct3D 12).

To rebuild `SpriteShaders.hpp` after changing a shader, compile them to SPIR-V and replace the
matching arrays with the new bytes:

    glslc -o sprite.vert.spv -c sprite.vert
    glslc -o sprite.frag.spv -c sprite.frag

The vertex layout is `float2 position, float2 uv, ubyte4 color`, and the vertex shader takes a
single uniform block of `float2 scale, float2 translate` mapping pixels to clip space.
