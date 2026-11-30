#include "impl.hpp"

// VA 0x43fc60. The callback can change the matrix, hide flag, and debug
// global; the camera pointer itself is captured before that callback.
void ModelViewer::update_transform() {
    CameraOutput* camera = root->camera;
    transform.vtable->update(&transform, elapsed, 1, 0, 0);
    // The original makes three sequential 16-byte transfers. Preserve their
    // order even if a caller supplies overlapping source and destination.
    for (unsigned block = 0; block < 3; ++block) {
        uint8_t chunk[16];
        for (unsigned i = 0; i < 16; ++i) chunk[i] = transform.matrix[block * 16 + i];
        for (unsigned i = 0; i < 16; ++i) camera->matrix[block * 16 + i] = chunk[i];
    }
    if (!hide_diagnostics) {
        // Original float offsets: camera +68/+6c/+70, then +5c/+60/+64.
        // Copy bytes into floats to avoid alignment and aliasing assumptions.
        float pos[3], dir[3];
        uint8_t* p = reinterpret_cast<uint8_t*>(pos);
        uint8_t* d = reinterpret_cast<uint8_t*>(dir);
        for (unsigned i = 0; i < 12; ++i) {
            p[i] = camera->matrix[0x24 + i];
        }
        DebugOutput* output = model_viewer_debug_output;
        output->vtable->print(output, 2, 9, 10, "Cam Pos: %.2f %.2f %.2f", (double)pos[0], (double)pos[1], (double)pos[2]);
        // The first print is allowed to change both the output object and matrix.
        for (unsigned i = 0; i < 12; ++i) d[i] = camera->matrix[0x18 + i];
        output = model_viewer_debug_output;
        output->vtable->print(output, 2, 10, 10, "Cam Dir: %.2f %.2f %.2f", (double)dir[0], (double)dir[1], (double)dir[2]);
    }
}
