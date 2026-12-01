// Behavioral reconstruction of selected gaAudioAnalysis methods. See provenance.
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <vector>

namespace track_volume {
struct Beat { float time, transient = 0, span = 0; };
struct Section { float start, loudness = 0; int beat = 0; };
struct Analysis {
    std::vector<Beat> beats;
    std::vector<Section> sections;
    std::vector<float> rms;
    float first_beat = 0, end = 0;
    int first_bar = 0, time_signature = 4;
};
static int frame(float time) { return static_cast<int>(std::floor(float(44100.0 * time / 256.0) + .5f)); }
static float interval_rms(const std::vector<float>& rms, float from, float to) {
    int begin = frame(from), end = std::min(frame(to), int(rms.size()));
    if (begin < 0) throw std::out_of_range("negative RMS frame; original accesses invalid memory");
    float sum = 0, count = 0;
    for (int i = begin; i < end; ++i) { sum = float(double(sum) + float(double(rms[i]) * rms[i])); count += 1; }
    return count ? float(std::sqrt(float(double(sum) / count))) : 0;
}
void measure_beat_transients(Analysis& a) {
    for (auto& beat : a.beats) {
        int start = frame(float(double(beat.time) + a.first_beat)) - 3;
        float value = 0, count = 0;
        for (int i = start; i < start + 15; ++i) {
            if (i >= 0 && i < int(a.rms.size())) {
                value = float(double(value) + float(double(a.rms[i]) * a.rms[i])); ++count;
            }
            // The division and square root occur inside the loop in original IL.
            if (count > 0) value = float(double(value) / count);
            value = float(std::sqrt(value));
        }
        beat.transient = value;
    }
}
void normalise_beat_transients(Analysis& a) {
    if (a.beats.empty()) return;
    auto mm = std::minmax_element(a.beats.begin(), a.beats.end(), [](const Beat& x, const Beat& y) { return x.transient < y.transient; });
    float low = mm.first->transient, range = float(double(mm.second->transient) - low);
    for (auto& beat : a.beats) {
        beat.transient = float(double(beat.transient) - low);
        if (range > 0) beat.transient = float(double(beat.transient) / range);
        beat.transient = std::clamp(beat.transient, 0.f, 1.f);
    }
}
int estimate_bar_grid(const Analysis& a) {
    float best = 0; int phase = 0, n = int(a.beats.size());
    for (int p = 0; p < 4; ++p) {
        int count = 0, hits = 0, section = 1; float changes = 0, alignment = 0;
        for (int i = p; i < n - 4; i += 4) {
            int prev = i - 4;
            if (prev < 0 || prev + 7 >= n) continue;
            float cur = 0, old = 0;
            for (int k = 0; k < 4; ++k) {
                float x = a.beats[i+k].transient, y = a.beats[prev+k].transient;
                cur = float(double(cur) + float(double(x)*x)); old = float(double(old) + float(double(y)*y));
            }
            float delta = float(double(cur)-old); changes = float(double(changes) + float(double(delta)*delta)); ++count;
            float now = a.beats[i].time, before = a.beats[prev].time;
            float half = float(double(now)-a.beats[i-1].time) * .5f;
            if (now > before) while (section < int(a.sections.size()) && a.sections[section].start < now) {
                float s = a.sections[section++].start;
                float dist = std::min(std::abs(float(double(before)-s)), std::abs(float(double(now)-s)));
                float ratio = float(double(dist)/half);
                alignment = float(double(alignment) + std::clamp(ratio, 0.f, 1.f)); ++hits;
            }
        }
        float score = float(double(changes)/float(count));
        if (hits) score = float(double(score) + .5 * std::clamp(float(1.0-float(double(alignment)/hits)), 0.f, 1.f));
        if (!p) score *= 1.1f;
        if (score > best) { best = score; phase = p; }
    }
    return phase;
}
void analyse_bars(Analysis& a) {
    if (a.beats.empty()) return;
    measure_beat_transients(a); normalise_beat_transients(a); a.first_bar = estimate_bar_grid(a);
}
void snap_sections_to_bars(Analysis& a) {
    if (a.time_signature <= 0 || a.first_bar < 0) throw std::invalid_argument("invalid bar grid");
    for (size_t s = 1; s < a.sections.size(); ++s) {
        float best = -1, time = -1; int index = -1;
        for (int i = a.first_bar; i < int(a.beats.size()); i += a.time_signature) {
            float dist = std::abs(float(double(a.beats[i].time) - a.sections[s].start));
            if (best < 0 || dist < best) { best = dist; time = a.beats[i].time; index = i; }
        }
        a.sections[s].start = time; a.sections[s].beat = index;
    }
}
void measure_section_loudness(Analysis& a) {
    if (a.rms.empty()) return;
    float low = 0, high = 0;
    for (size_t i = 0; i < a.sections.size(); ++i) {
        float end = i+1 < a.sections.size() ? float(double(a.sections[i+1].start)+a.first_beat) : a.end;
        float v = interval_rms(a.rms, float(double(a.sections[i].start)+a.first_beat), end);
        a.sections[i].loudness = v;
        if (!i) low = high = v; else { low = std::min(low,v); high = std::max(high,v); }
    }
    if (a.sections.size() <= 1) return;
    float top = float((double(high)-low)/(double(std::max(high,.3f))-low));
    // Equal loudness values compare equivalent; the original MSVC sort is not stable.
    // This host std::sort may assign different ranks to tied sections.
    std::sort(a.sections.begin(), a.sections.end(), [](const Section& x, const Section& y) { return x.loudness < y.loudness; });
    for (size_t i = 0; i < a.sections.size(); ++i)
        a.sections[i].loudness = float(double(float(double(float(i))/float(a.sections.size()-1))) * top);
    std::sort(a.sections.begin(), a.sections.end(), [](const Section& x, const Section& y) { return x.beat < y.beat; });
}
void measure_beat_span_volumes(Analysis& a) {
    if (a.rms.empty()) return;
    float low = 0, high = 0;
    for (size_t i = 0; i < a.beats.size(); ++i) {
        float end = i+1 < a.beats.size() ? float(double(a.beats[i+1].time)+a.first_beat) : a.end;
        float v = interval_rms(a.rms, float(double(a.beats[i].time)+a.first_beat), end);
        a.beats[i].span = v;
        if (!i) low = high = v; else { low = std::min(low,v); high = std::max(high,v); }
    }
    float range = float(double(std::max(high,.3f))-low);
    for (auto& b : a.beats) b.span = float((double(b.span)-low)/range);
}
std::vector<float> write_bars(const Analysis& a) {
    if (a.time_signature <= 0 || a.first_bar < 0) throw std::invalid_argument("invalid bar grid");
    std::vector<float> out;
    for (int i = a.first_bar; i < int(a.beats.size()); i += a.time_signature) out.push_back(a.beats[i].time);
    return out;
}
} // namespace track_volume
