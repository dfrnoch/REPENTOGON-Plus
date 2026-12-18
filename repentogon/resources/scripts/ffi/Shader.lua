ffi.cdef [[
    struct Shader {
        const bool Initialized : 0x4; // PORT 1.9.7.20 UNVERIFIED: no zhl struct mapping
        private const struct VertexDescriptor* VertexAttributes : 0x8; // PORT 1.9.7.20 UNVERIFIED: no zhl struct mapping
        private unsigned int NumVertexAttributes : 0xc; // PORT 1.9.7.20 UNVERIFIED: no zhl struct mapping
    } : 0x28;

    struct VertexDescriptor {
        const char* Name : 0x0; // PORT 1.9.7.20 UNVERIFIED: no zhl struct mapping
        unsigned int Format : 0x4; // PORT 1.9.7.20 UNVERIFIED: no zhl struct mapping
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
