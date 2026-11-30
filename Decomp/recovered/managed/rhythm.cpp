// Readable reconstruction of gaAudioAnalysis rhythm post-processing.
// See ../rhythm/PROVENANCE.md. The native Degara tracker is not included.
#include <algorithm>
#include <vector>

namespace recovered::rhythm {
struct Beat { float time = 0, volume = 0, extra = 0; };
struct Analysis {
    float bpm = 0;
    float first_beat = 0;
    std::vector<Beat> beats;
    std::vector<float> estimates, bpm_intervals;
};
struct TrackerOutput {
    float bpm = 0;
    std::vector<float> ticks, estimates, bpm_intervals;
};

// This is the portion of analyse_rhythm_2013 after the tracker computes.
// The caller must supply actual RhythmExtractor2013 outputs.
void apply_tracker_output(Analysis& a, const TrackerOutput& out, float start) {
    a.bpm = out.bpm;
    a.estimates = out.estimates;
    a.bpm_intervals = out.bpm_intervals;
    a.beats.resize(out.ticks.size());
    for (size_t i = 0; i < out.ticks.size(); ++i) a.beats[i].time = out.ticks[i];
    auto first = a.beats.begin();
    while (first != a.beats.end() && double(first->time) < double(start)) ++first;
    a.beats.erase(a.beats.begin(), first);
    a.first_beat = 0;
    if (!a.beats.empty()) {
        a.first_beat = a.beats.front().time;
        for (auto& beat : a.beats)
            beat.time = float(double(beat.time) - double(a.first_beat));
    }
}
float get_beat_span(const Analysis& a) {
    if (a.beats.empty()) return 0;
    return float(double(a.beats.back().time) - double(a.beats.front().time));
}
void adjust_bpm(Analysis& a) {
    if (a.beats.size() >= 2)
        a.bpm = float(double(float(a.beats.size() - 1)) /
                      (double(a.beats.back().time) - double(a.beats.front().time)) * 60.0);
    if (!(double(a.bpm) < 100.0)) return;
    a.bpm *= 2.0f;
    std::vector<Beat> doubled;
    doubled.reserve(a.beats.size() * 2);
    float interval = 0.5f;
    for (size_t i = 0; i < a.beats.size(); ++i) {
        if (i + 1 < a.beats.size())
            interval = float(double(a.beats[i + 1].time) - double(a.beats[i].time));
        doubled.push_back({a.beats[i].time, 0, 0});
        doubled.push_back({float(double(a.beats[i].time) + double(interval) * 0.5), 0, 0});
    }
    a.beats.swap(doubled);
}
}
