// Shader base non-deleting destructor (original VA 0x52c9f0, 7 bytes).
// The original body only restores the base-class vtable pointer at offset 0:
//     mov dword ptr [ecx], 0x9fe7e0
//     ret
// 0x9fe7e0 is a fixed address in the original image, so it is modelled as a
// literal pointer value rather than a relocation against an unexported symbol.
struct ShaderBase {
    void *vftable;              // 0x00: vtable pointer

    ~ShaderBase();
};

ShaderBase::~ShaderBase() {
    vftable = (void *)0x9fe7e0;
}
