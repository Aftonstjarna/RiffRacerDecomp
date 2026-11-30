#ifndef MODEL_VIEWER_TRANSFORM_UPDATE_HPP
#define MODEL_VIEWER_TRANSFORM_UPDATE_HPP
#include <stdint.h>

#if defined(_MSC_VER)
#define RIFF_THISCALL __thiscall
#define RIFF_CDECL __cdecl
#elif defined(__i386__)
#define RIFF_THISCALL __attribute__((thiscall))
#define RIFF_CDECL __attribute__((cdecl))
#else
#define RIFF_THISCALL
#define RIFF_CDECL
#endif

// These partial layouts describe only the 32-bit original's observed fields.
struct ViewerTransform;
typedef void (RIFF_THISCALL *TransformUpdate)(ViewerTransform*, float, int, int, int);
struct ViewerTransformVtable { void* reserved[2]; TransformUpdate update; };
struct ViewerTransform { ViewerTransformVtable* vtable; uint8_t matrix[48]; };
struct CameraOutput { uint8_t unknown[0x44]; uint8_t matrix[48]; };
struct ViewerRoot { uint8_t unknown[0x1ac]; CameraOutput* camera; };
struct DebugOutput;
typedef void (RIFF_CDECL *DebugPrint)(DebugOutput*, int, int, int, const char*, ...);
struct DebugOutputVtable { void* unknown[0x30]; DebugPrint print; };
struct DebugOutput { DebugOutputVtable* vtable; };

// Supplied by the engine integration. The original uses its global at 0xc0d408.
extern DebugOutput* model_viewer_debug_output;
struct ModelViewer {
    ViewerRoot* root;
    uint8_t unknown_04[0x68];
    float elapsed;
    uint8_t unknown_70[0x48];
    ViewerTransform transform;
    uint8_t unknown_ec[0x4c];
    uint8_t hide_diagnostics;
    void update_transform();
};
#endif
