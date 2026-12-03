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

} // namespace rr::recovered
