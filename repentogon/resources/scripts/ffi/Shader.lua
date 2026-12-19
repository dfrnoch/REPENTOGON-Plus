ffi.cdef [[
    struct Shader {
        // PORT 1.9.7.20: KAGE::Graphics::Shader is 0x54 bytes (constructor .20 0xa3e440); flags at +0x4 (bit 0 initialized),
        // name at +0x8, vertex descriptor at +0xc and its length at +0x10 (Initialize .20 0xa2e230). See KAGE_Graphics_Shader.zhl.
        const bool Initialized : 0x4;
        private const struct VertexDescriptor* VertexAttributes : 0xc;
        private unsigned int NumVertexAttributes : 0x10;
    } : 0x54;

    struct VertexDescriptor {
        const char* Name : 0x0; // PORT 1.9.7.20: copied by Initialize .20 0xa2e230 as {name, format} pairs
        unsigned int Format : 0x4;
    };

    typedef struct Shader* ShaderPtr;
]]

local ShaderMT
ShaderMT = {
    __type = "Shader",
}

ShaderMT.__index = ShaderMT

local ShaderT = ffi.metatype("struct Shader", ShaderMT)

Shader = setmetatable({}, {
    __class = ShaderMT,
})
