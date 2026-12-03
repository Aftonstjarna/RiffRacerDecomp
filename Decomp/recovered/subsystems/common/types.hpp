#pragma once
// Shared canonical types for integrated Tier-3 behavioral recovery subsystems.
#include <cstddef>
#include <cstdint>
#include <vector>

namespace rr::recovered {

struct Vec3 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
};

struct Mat4 {
    float m[16] = {
        1.0f, 0.0f, 0.0f, 0.0f,
        0.0f, 1.0f, 0.0f, 0.0f,
        0.0f, 0.0f, 1.0f, 0.0f,
        0.0f, 0.0f, 0.0f, 1.0f,
    };
};

// Native 3x4 row/axis matrix layout used by elMatrix::scaleBy (3 axes + translation).
struct Matrix3x4 {
    float values[12]{};
};

struct Beat {
    float time = 0.0f;
    float transient = 0.0f;
    float span = 0.0f;
};

struct Section {
    float start = 0.0f;
    float loudness = 0.0f;
    int beat = 0;
};

struct Span {
    float start = 0.0f;
    float end = 0.0f;
};

struct FeatureMatrix {
    std::size_t rows = 0;
    std::size_t frames = 0;
    std::size_t analysed = 0;
    std::vector<float> values;
};

struct AnalysisState {
    float raw_duration = 0.0f;
    float first_activity = -1.0f;
    float end = 0.0f;
    float bpm = 0.0f;
    float first_beat = 0.0f;
    int first_bar = 0;
    int time_signature = 4;
    std::vector<float> rms;
    std::vector<Span> fade_in;
    std::vector<Span> fade_out;
    std::vector<Beat> beats;
    std::vector<Section> sections;
    std::vector<float> estimates;
    std::vector<float> bpm_intervals;
};

struct WideStringView {
    const char16_t* data = nullptr;
    std::size_t length = 0;
};

struct NarrowStringView {
    const char* data = nullptr;
    std::size_t length = 0;
};

// Native inline narrow-string buffer layout (buffer[16] + length + capacity = 0x18 bytes).
struct InlineNarrowText {
    std::uint8_t buffer[16]{};
    std::uint32_t length = 0;
    std::uint32_t capacity = 15;
};
static_assert(sizeof(InlineNarrowText) == 0x18, "InlineNarrowText size mismatch");

// Native 3-word 32-bit vector header (begin / end / capacity_end = 0x0c bytes).
struct VectorHeader32 {
    std::uint32_t begin = 0;
    std::uint32_t end = 0;
    std::uint32_t capacity_end = 0;
};
static_assert(sizeof(VectorHeader32) == 0x0c, "VectorHeader32 size mismatch");

} // namespace rr::recovered
