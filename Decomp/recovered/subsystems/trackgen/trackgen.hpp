#pragma once
// Integrated Tier-3 behavioral recovery for gaAudioAnalysis track generation.
// Consolidates analysis_volume, feature_matrix, rhythm, sbic_sections, and volume_bars.
#include "../common/types.hpp"
#include <vector>

namespace rr::recovered::trackgen {

struct VolumeAlgorithms {
    virtual ~VolumeAlgorithms() = default;
    // Original FrameCutter defaults: frameSize=11025, hopSize=256, then RMS.
    virtual std::vector<float> frame_rms(const std::vector<float>& pcm) = 0;
    // Original FadeDetection: frameRate=44100/256, low=0.2, high=0.85, minLength=3.0.
    virtual void fades(const std::vector<float>& rms, float frame_rate,
                       float low, float high, float min_length,
                       std::vector<Span>& in, std::vector<Span>& out) = 0;
};

struct TrackerOutput {
    float bpm = 0.0f;
    std::vector<float> ticks;
    std::vector<float> estimates;
    std::vector<float> bpm_intervals;
};

struct SbicParams {
    int size1 = 300;
    int inc1 = 60;
    int size2 = 160;
    int inc2 = 16;
    int min_length = 258;
    float cpw = 5.0f;
};

// Stage 1: gaAudioAnalysis.analyse_volume (0x06000EB2, RVA 0x2c566c).
void analyse_volume(AnalysisState& a, std::vector<float>& pcm, VolumeAlgorithms& algorithms);

// Stage 2: gaAudioAnalysis.generateFeatureMatrix (0x06000EA8).
FeatureMatrix generate_feature_matrix(const std::vector<float>& audio);

// Stage 3: rhythm post-processing (gaAudioAnalysis.analyse_rhythm_2013 tail, getBeatSpan, adjustBpm).
void apply_tracker_output(AnalysisState& a, const TrackerOutput& out, float start);
float get_beat_span(const AnalysisState& a);
void adjust_bpm(AnalysisState& a);

// Stage 4: SBic segmentation and section times (gaAudioAnalysis.analyse_sections).
std::vector<int> sbic_compute(const FeatureMatrix& m, SbicParams p);
std::vector<int> sbic_retry(const FeatureMatrix& m, float end, int sample_rate);
std::vector<Section> section_times(const std::vector<int>& seg, int sample_rate,
                                   float end, float first_beat);

// Stage 5: Beat transients, bar grid, deduplicated section snapping & loudness, beat spans.
void measure_beat_transients(AnalysisState& a);
void normalise_beat_transients(AnalysisState& a);
int estimate_bar_grid(const AnalysisState& a);
void analyse_bars(AnalysisState& a);
void snap_sections_to_bars(AnalysisState& a);
void measure_section_loudness(AnalysisState& a, int sample_rate = 44100, int rms_hop = 256);
void measure_beat_span_volumes(AnalysisState& a);
std::vector<float> write_bars(const AnalysisState& a);

} // namespace rr::recovered::trackgen
