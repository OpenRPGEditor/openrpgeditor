# Sprite shaders

`sprite.vert` and `sprite.frag` are the shaders used by `Renderer` for every textured or
solid-colored quad the editor draws. `SpriteShaders.hpp` contains their compiled forms for
each SDL_GPU driver.

To rebuild `SpriteShaders.hpp` after changing a shader:

1. Compile to SPIR-V (Vulkan):

       glslc -o sprite.vert.spv -c sprite.vert
       glslc -o sprite.frag.spv -c sprite.frag

2. Use [SDL_shadercross](https://github.com/libsdl-org/SDL_shadercross) to produce the
   DXBC (Direct3D 12) and MSL (Metal) variants:

       shadercross sprite.vert.spv -s SPIRV -d DXBC -t vertex -e main -o sprite.vert.dxbc
       shadercross sprite.frag.spv -s SPIRV -d DXBC -t fragment -e main -o sprite.frag.dxbc
       shadercross sprite.vert.spv -s SPIRV -d MSL -t vertex -e main -o sprite.vert.metal
       shadercross sprite.frag.spv -s SPIRV -d MSL -t fragment -e main -o sprite.frag.metal

3. On macOS, build the metallibs:

       xcrun -sdk macosx metal -o sprite.vert.ir -c sprite.vert.metal
       xcrun -sdk macosx metallib -o sprite.vert.metallib sprite.vert.ir
       (and the same for sprite.frag)

4. Convert each binary to a byte array and replace the matching array in `SpriteShaders.hpp`.

The vertex layout is `float2 position, float2 uv, ubyte4 color`, and the vertex shader takes a
single uniform block of `float2 scale, float2 translate` mapping pixels to clip space.
