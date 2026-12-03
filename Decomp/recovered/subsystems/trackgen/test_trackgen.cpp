#include "trackgen.hpp"
#include <cassert>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <vector>

using namespace rr::recovered;
using namespace rr::recovered::trackgen;

namespace {
struct MockAlgorithms : VolumeAlgorithms {
    std::vector<float> rms_out;
    std::vector<Span> in_out;
    std::vector<Span> out_out;
    float last_rate = 0.0f;
    std::vector<float> frame_rms(const std::vector<float>&) override { return rms_out; }
    void fades(const std::vector<float>&, float frame_rate, float, float, float,
               std::vector<Span>& in, std::vector<Span>& out) override {
        last_rate = frame_rate;
        in = in_out;
        out = out_out;
    }
};

bool approx(float a, float b, float eps = 1e-4f) {
    return std::abs(a - b) <= eps;
}
} // namespace

int main() {
    // 1. Volume / RMS trim + fade clamping + silent-input guard.
    {
        AnalysisState a;
        a.raw_duration = 1.0f;
        std::vector<float> pcm(44100, 0.5f);
        MockAlgorithms alg;
        alg.rms_out = {0.0f, 0.01f, 0.02f, 0.0f, 0.0f};
        alg.in_out = {{0.0f, 0.5f}};
        alg.out_out = {{0.01f, 2.0f}};
        analyse_volume(a, pcm, alg);
        assert(a.first_activity >= 0.0f);
        assert(a.rms.size() == 3);
        assert(a.end < 0.03f);
        assert(pcm.size() < 44100);
        assert(a.fade_out.size() == 1 && approx(a.fade_out[0].end, a.end));

        AnalysisState silent;
        silent.raw_duration = 0.5f;
        std::vector<float> zero_pcm(1000, 0.0f);
        alg.rms_out = {0.0f, 0.0f, 0.0f};
        bool threw = false;
        try {
            analyse_volume(silent, zero_pcm, alg);
        } catch (const std::runtime_error&) {
            threw = true;
        }
        assert(threw);
    }

    // 2. Feature matrix generation (8xN layout, finite values, expected sizing).
    {
        std::vector<float> audio(44100, 0.0f);
        for (std::size_t i = 0; i < audio.size(); ++i) {
            audio[i] = 0.25f * std::sin(2.0f * 3.14159265f * 440.0f * float(i) / 44100.0f);
        }
        auto m = generate_feature_matrix(audio);
        assert(m.rows == 8);
        assert(m.frames == audio.size() / 1024 + 5);
        assert(m.values.size() == m.rows * m.frames);
        for (float v : m.values) assert(std::isfinite(v));
    }

    // 3. Rhythm post-processing & <100 BPM doubling.
    {
        AnalysisState a;
        TrackerOutput out;
        out.bpm = 80.0f;
        // Beats spaced 0.75s apart (80 BPM) starting at 0.25s; trimmed before 0.5s.
        out.ticks = {0.25f, 1.0f, 1.75f, 2.5f, 3.25f};
        apply_tracker_output(a, out, 0.5f);
        assert(a.beats.size() == 4);
        assert(approx(a.first_beat, 1.0f));
        assert(approx(a.beats.front().time, 0.0f));
        assert(approx(get_beat_span(a), 2.25f));
        adjust_bpm(a);
        assert(approx(a.bpm, 160.0f, 0.1f));
        assert(a.beats.size() == 8);
        assert(approx(a.beats[1].time, 0.375f, 1e-3f));
    }

    // 4. SBic segmentation + retry + section times.
    {
        FeatureMatrix m;
        m.rows = 8;
        m.frames = 900;
        m.analysed = 900;
        m.values.resize(m.rows * m.frames, 0.0f);
        for (std::size_t r = 0; r < m.rows; ++r) {
            for (std::size_t f = 0; f < m.frames; ++f) {
                float base = f < 450 ? -2.0f : 5.0f;
                float osc = 0.5f * std::sin(float(f) * 0.2f + float(r));
                m.values[r * m.frames + f] = base + osc;
            }
        }
        auto seg = sbic_retry(m, 21.0f, 44100);
        assert(seg.size() >= 2);
        assert(seg.front() == 0 && seg.back() == 899);
        auto sections = section_times(seg, 44100, 21.0f, 0.0f);
        assert(!sections.empty() && approx(sections.front().start, 0.0f));
    }

    // 5. Bars, beat transients, deduplicated section snapping & loudness, beat spans.
    {
        AnalysisState a;
        a.first_beat = 0.0f;
        a.end = 10.0f;
        a.time_signature = 4;
        a.rms.assign(2000, 0.1f);
        for (int i = 300; i < 600; ++i) a.rms[i] = 0.4f;
        for (int i = 1000; i < 1500; ++i) a.rms[i] = 0.9f;
        for (int i = 0; i < 16; ++i) {
            a.beats.push_back(Beat{float(i) * 0.5f, 0.0f, 0.0f});
        }
        a.sections = {{0.0f, 0.0f, 0}, {2.1f, 0.0f, 0}, {5.9f, 0.0f, 0}};
        analyse_bars(a);
        assert(a.first_bar >= 0 && a.first_bar < 4);
        snap_sections_to_bars(a);
        for (std::size_t i = 1; i < a.sections.size(); ++i) {
            assert(a.sections[i].beat >= a.first_bar);
            assert((a.sections[i].beat - a.first_bar) % a.time_signature == 0);
        }
        measure_section_loudness(a);
        assert(a.sections.size() == 3);
        for (const auto& s : a.sections) {
            assert(s.loudness >= 0.0f && s.loudness <= 1.0f);
        }
        measure_beat_span_volumes(a);
        for (const auto& b : a.beats) {
            assert(std::isfinite(b.span));
        }
        auto bars = write_bars(a);
        assert(!bars.empty());
    }

    std::cout << "PASS: subsystems/trackgen all 5 stages and deduplicated bar/loudness checks\n";
    return 0;
}
