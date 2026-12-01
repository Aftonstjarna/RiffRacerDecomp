// Semantic reconstruction of gaAudioAnalysis.analyse_volume, 0x06000EB2,
// RVA 0x2c566c. Native Essentia algorithms are supplied by the caller.
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <stdexcept>
#include <vector>

namespace recovered_volume {
struct Span { float start, end; };
struct Analysis {
    float raw_duration;             // original object +16
    float first_activity = -1;      // +164
    float end = 0;                  // +168
    std::vector<float> rms;         // +96
    std::vector<Span> fade_in;      // +60
    std::vector<Span> fade_out;     // +72
};
struct Algorithms {
    virtual ~Algorithms() = default;
    // Original FrameCutter defaults, frameSize=11025, hopSize=256, then RMS.
    virtual std::vector<float> frame_rms(const std::vector<float>& pcm) = 0;
    // Original FadeDetection: frameRate=44100/256, low=.2, high=.85,
    // minLength=3.0. Outputs are pairs of seconds.
    virtual void fades(const std::vector<float>& rms, float frame_rate,
                       float low, float high, float min_length,
                       std::vector<Span>& in, std::vector<Span>& out) = 0;
};
void analyse_volume(Analysis& a, std::vector<float>& pcm, Algorithms& algorithms) {
    constexpr int rate = 44100, hop = 256;
    const float threshold = static_cast<float>(std::sqrt(static_cast<double>(static_cast<float>(std::pow(10.0, -5.0)))));
    const float step = static_cast<float>(static_cast<double>(hop) / rate);
    a.rms = algorithms.frame_rms(pcm);
    a.first_activity = -1.0f;
    a.end = a.raw_duration;
    float time = 0.0f;
    bool active = false;
    int index = 0, last = -1;
    for (float value : a.rms) {
        if (value >= threshold) {
            if (a.first_activity < 0.0f) a.first_activity = time;
            active = true;
        } else {
            if (active) { a.end = time; last = index; }
            active = false;
        }
        time = static_cast<float>(static_cast<double>(time) + step);
        ++index;
    }
    if (active) { a.end = time; last = index; }
    // The original forms an invalid iterator for a completely silent input.
    if (last < 0) throw std::runtime_error("original silent-input erase is undefined");
    if (static_cast<std::size_t>(last) < a.rms.size()) a.rms.resize(last);
    const int keep = static_cast<int>(static_cast<double>(a.end) * static_cast<float>(rate));
    if (keep < 0) throw std::runtime_error("negative original trim index");
    if (static_cast<std::size_t>(keep) < pcm.size()) pcm.resize(keep);
    std::vector<Span> in, out;
    algorithms.fades(a.rms, static_cast<float>(static_cast<double>(rate) / hop), .2f, .85f, 3.f, in, out);
    for (auto span : in) { span.end = std::min(span.end, a.end); a.fade_in.push_back(span); }
    for (auto span : out) { span.end = std::min(span.end, a.end); a.fade_out.push_back(span); }
}
}
