#include "trackgen.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <limits>
#include <stdexcept>

namespace rr::recovered::trackgen {

namespace {
constexpr int kFeatureWindow = 2048;
constexpr int kFeatureHop = 1024;
constexpr int kMelBands = 40;
constexpr int kMfccCoeffs = 8;
constexpr double kPi = 3.14159265358979323846;

double mel_from_hz(double f) { return 1127.01048 * std::log1p(f / 700.0); }
double hz_from_mel(double m) { return 700.0 * std::expm1(m / 1127.01048); }

int rms_frame(float time, int sample_rate, int rms_hop) {
    return static_cast<int>(std::floor(
        float(double(float(sample_rate)) * time / float(rms_hop)) + 0.5f));
}

float interval_rms(const std::vector<float>& rms, float from, float to,
                   int sample_rate, int rms_hop) {
    int begin = rms_frame(from, sample_rate, rms_hop);
    int end = std::min(rms_frame(to, sample_rate, rms_hop), int(rms.size()));
    if (begin < 0) throw std::out_of_range("negative RMS frame; original accesses invalid memory");
    float sum = 0.0f;
    float count = 0.0f;
    for (int i = begin; i < end; ++i) {
        sum = float(double(sum) + float(double(rms[i]) * rms[i]));
        count += 1.0f;
    }
    return count ? float(std::sqrt(float(double(sum) / count))) : 0.0f;
}

float sbic_logdet(const FeatureMatrix& m, int first, int last) {
    const int n = last - first + 1;
    const float z = float(1.0 / double(n));
    const float zz = z * z;
    float result = 0.0f;
    for (std::size_t row = 0; row < m.rows; ++row) {
        float sum = 0.0f;
        float squares = 0.0f;
        for (int i = first; i <= last; ++i) {
            float x = m.values[row * m.frames + std::size_t(i)];
            sum += x;
            squares += x * x;
        }
        float variance = squares * z - sum * sum * zz;
        result += variance > 1e-5f ? float(std::log(double(variance))) : -5.0f;
    }
    return result;
}

float sbic_score(const FeatureMatrix& m, int first, int last, int split, float cpw, bool search) {
    const int n = last - first + 1;
    const int n1 = split - first + 1;
    const int n2 = n - n1;
    const float total = sbic_logdet(m, first, last);
    const float a = sbic_logdet(m, first, split);
    const float b = sbic_logdet(m, split + 1, last);
    const float penalty = float(std::log(double(float(n)))) * float(2 * m.rows) * cpw;
    const float left = search ? float(n1) : float(n1 - 1);
    const float right = search ? float(n2) : float(n2 + 1);
    return float(double((right * b + left * a - float(n) * total) + penalty) * 0.5);
}

int sbic_find_change(const FeatureMatrix& m, int first, int last, int inc, float cpw) {
    const int n = last - first + 1;
    int best = 0;
    float min_val = std::numeric_limits<float>::max();
    const float total = sbic_logdet(m, first, last);
    const float penalty = float(std::log(double(float(n)))) * float(2 * m.rows) * cpw;
    for (int shift = inc - 1; shift < n - inc; shift += inc) {
        const int n1 = shift + 1;
        const int n2 = n - n1;
        const float a = sbic_logdet(m, first, first + shift);
        const float b = sbic_logdet(m, first + shift + 1, last);
        const float d = float(double((float(n2) * b + float(n1) * a - float(n) * total) + penalty) * 0.5);
        if (d < min_val) {
            min_val = d;
            best = shift;
        }
    }
    return min_val <= 0.0f ? first + best : 0;
}
} // namespace

void analyse_volume(AnalysisState& a, std::vector<float>& pcm, VolumeAlgorithms& algorithms) {
    constexpr int rate = 44100;
    constexpr int hop = 256;
    const float threshold = static_cast<float>(std::sqrt(static_cast<double>(static_cast<float>(std::pow(10.0, -5.0)))));
    const float step = static_cast<float>(static_cast<double>(hop) / rate);
    a.rms = algorithms.frame_rms(pcm);
    a.first_activity = -1.0f;
    a.end = a.raw_duration;
    float time = 0.0f;
    bool active = false;
    int index = 0;
    int last = -1;
    for (float value : a.rms) {
        if (value >= threshold) {
            if (a.first_activity < 0.0f) a.first_activity = time;
            active = true;
        } else {
            if (active) {
                a.end = time;
                last = index;
            }
            active = false;
        }
        time = static_cast<float>(static_cast<double>(time) + step);
        ++index;
    }
    if (active) {
        a.end = time;
        last = index;
    }
    // The original forms an invalid iterator for a completely silent input.
    if (last < 0) throw std::runtime_error("original silent-input erase is undefined");
    if (static_cast<std::size_t>(last) < a.rms.size()) a.rms.resize(static_cast<std::size_t>(last));
    const int keep = static_cast<int>(static_cast<double>(a.end) * static_cast<float>(rate));
    if (keep < 0) throw std::runtime_error("negative original trim index");
    if (static_cast<std::size_t>(keep) < pcm.size()) pcm.resize(static_cast<std::size_t>(keep));
    std::vector<Span> in, out;
    algorithms.fades(a.rms, static_cast<float>(static_cast<double>(rate) / hop), 0.2f, 0.85f, 3.0f, in, out);
    for (auto span : in) {
        span.end = std::min(span.end, a.end);
        a.fade_in.push_back(span);
    }
    for (auto span : out) {
        span.end = std::min(span.end, a.end);
        a.fade_out.push_back(span);
    }
}

FeatureMatrix generate_feature_matrix(const std::vector<float>& audio) {
    FeatureMatrix result{
        std::size_t(kMfccCoeffs),
        audio.size() / kFeatureHop + 5,
        audio.empty() ? 0 : (audio.size() + kFeatureHop - 1) / kFeatureHop + 1,
        {},
    };
    result.values.assign(result.rows * result.frames, 0.0f);

    std::array<float, kFeatureWindow> window{};
    double sum = 0.0;
    for (int i = 0; i < kFeatureWindow; ++i) {
        window[i] = float(0.44959 - 0.49364 * std::cos(2.0 * kPi * i / (kFeatureWindow - 1)) +
                          0.05677 * std::cos(4.0 * kPi * i / (kFeatureWindow - 1)));
        sum += std::abs(window[i]);
    }
    for (auto& w : window) w = float(w * (2.0 / sum));

    std::array<std::array<double, kFeatureWindow / 2 + 1>, kMelBands> weights{};
    std::array<double, kMelBands + 2> points{};
    for (int i = 0; i < kMelBands + 2; ++i) {
        points[i] = hz_from_mel(mel_from_hz(11000.0) * i / (kMelBands + 1));
    }
    for (int b = 0; b < kMelBands; ++b) {
        double s = 0.0;
        const int first = int(points[b] / (44100.0 / kFeatureWindow) + 0.5);
        const int last = int(points[b + 2] / (44100.0 / kFeatureWindow) + 0.5);
        for (int j = first; j < last; ++j) {
            const double f = j * (44100.0 / kFeatureWindow);
            double w = 0.0;
            if (f >= points[b] && f < points[b + 1]) {
                w = (mel_from_hz(f) - mel_from_hz(points[b])) /
                    (mel_from_hz(points[b + 1]) - mel_from_hz(points[b]));
            } else if (f >= points[b + 1] && f < points[b + 2]) {
                w = (mel_from_hz(points[b + 2]) - mel_from_hz(f)) /
                    (mel_from_hz(points[b + 2]) - mel_from_hz(points[b + 1]));
            }
            weights[b][j] = w;
            s += w;
        }
        for (auto& w : weights[b]) w /= s;
    }

    std::array<std::array<double, kMelBands>, kMfccCoeffs> dct{};
    for (int k = 0; k < kMfccCoeffs; ++k) {
        for (int j = 0; j < kMelBands; ++j) {
            dct[k][j] = (k ? std::sqrt(2.0 / kMelBands) : std::sqrt(1.0 / kMelBands)) *
                        std::cos(kPi * k * (j + 0.5) / kMelBands);
        }
    }

    for (std::size_t frame = 0; frame < result.analysed; ++frame) {
        std::array<std::complex<double>, kFeatureWindow> x{};
        for (int i = 0; i < kFeatureWindow; ++i) {
            auto pos = static_cast<long long>(frame) * kFeatureHop - kFeatureHop + i;
            if (pos >= 0 && static_cast<std::size_t>(pos) < audio.size()) {
                x[i] = float(audio[pos] * window[i]);
            }
        }
        for (unsigned i = 1, j = 0; i < kFeatureWindow; ++i) {
            unsigned bit = kFeatureWindow / 2;
            for (; j & bit; bit >>= 1) j ^= bit;
            j ^= bit;
            if (i < j) std::swap(x[i], x[j]);
        }
        for (int len = 2; len <= kFeatureWindow; len *= 2) {
            const auto step = std::polar(1.0, -2.0 * kPi / len);
            for (int i = 0; i < kFeatureWindow; i += len) {
                std::complex<double> w = 1.0;
                for (int j = 0; j < len / 2; ++j) {
                    const auto u = x[i + j];
                    const auto v = x[i + j + len / 2] * w;
                    x[i + j] = u + v;
                    x[i + j + len / 2] = u - v;
                    w *= step;
                }
            }
        }
        std::array<double, kMelBands> db{};
        for (int b = 0; b < kMelBands; ++b) {
            double energy = 0.0;
            for (int j = 0; j <= kFeatureWindow / 2; ++j) {
                energy += weights[b][j] * std::norm(x[j]);
            }
            db[b] = energy < 1e-9 ? -180.0 : 20.0 * std::log10(energy);
        }
        for (int k = 0; k < kMfccCoeffs; ++k) {
            double v = 0.0;
            for (int j = 0; j < kMelBands; ++j) v += dct[k][j] * db[j];
            result.values[std::size_t(k) * result.frames + frame] = float(v);
        }
    }
    return result;
}

void apply_tracker_output(AnalysisState& a, const TrackerOutput& out, float start) {
    a.bpm = out.bpm;
    a.estimates = out.estimates;
    a.bpm_intervals = out.bpm_intervals;
    a.beats.assign(out.ticks.size(), Beat{});
    for (std::size_t i = 0; i < out.ticks.size(); ++i) a.beats[i].time = out.ticks[i];
    auto first = a.beats.begin();
    while (first != a.beats.end() && double(first->time) < double(start)) ++first;
    a.beats.erase(a.beats.begin(), first);
    a.first_beat = 0.0f;
    if (!a.beats.empty()) {
        a.first_beat = a.beats.front().time;
        for (auto& beat : a.beats) {
            beat.time = float(double(beat.time) - double(a.first_beat));
        }
    }
}

float get_beat_span(const AnalysisState& a) {
    if (a.beats.empty()) return 0.0f;
    return float(double(a.beats.back().time) - double(a.beats.front().time));
}

void adjust_bpm(AnalysisState& a) {
    if (a.beats.size() >= 2) {
        a.bpm = float(double(float(a.beats.size() - 1)) /
                      (double(a.beats.back().time) - double(a.beats.front().time)) * 60.0);
    }
    if (!(double(a.bpm) < 100.0)) return;
    a.bpm *= 2.0f;
    std::vector<Beat> doubled;
    doubled.reserve(a.beats.size() * 2);
    float interval = 0.5f;
    for (std::size_t i = 0; i < a.beats.size(); ++i) {
        if (i + 1 < a.beats.size()) {
            interval = float(double(a.beats[i + 1].time) - double(a.beats[i].time));
        }
        doubled.push_back(Beat{a.beats[i].time, 0.0f, 0.0f});
        doubled.push_back(Beat{float(double(a.beats[i].time) + double(interval) * 0.5), 0.0f, 0.0f});
    }
    a.beats.swap(doubled);
}

std::vector<int> sbic_compute(const FeatureMatrix& m, SbicParams p) {
    if (m.frames < 2 || m.rows < 1 || m.values.size() != m.rows * m.frames ||
        p.size1 < 1 || p.inc1 < 1 || p.size2 < 1 || p.inc2 < 1) {
        throw std::invalid_argument("invalid SBic input");
    }
    const int frames = int(m.frames);
    if (frames <= p.min_length - 1) return {0, frames - 1};
    std::vector<int> seg;
    int first = 0;
    int last = -1;
    while (last < frames - 1) {
        last = std::min(last + p.size1, frames - 1);
        int hit = sbic_find_change(m, first, last, p.inc1, p.cpw);
        if (hit) {
            seg.push_back(hit);
            first = hit + p.inc1;
            last = first - 1;
        }
    }
    for (int i = 0; i < int(seg.size()); ++i) {
        first = std::max(0, seg[i] - p.size2 / 2);
        last = std::min(first + p.size2 - 1, frames - 1);
        int hit = sbic_find_change(m, first, last, p.inc2, p.cpw);
        if (hit) {
            const int prev = i ? seg[i - 1] : 0;
            const int next = i + 1 < int(seg.size()) ? seg[i + 1] : frames - 1;
            if (hit < prev || hit > next) {
                seg.erase(seg.begin() + i);
                --i;
            } else {
                seg[i] = hit;
            }
        }
    }
    seg.insert(seg.begin(), 0);
    seg.push_back(frames - 1);
    if (seg.size() == 2) return seg;
    while (seg.size() > 1 && seg[1] < p.min_length) seg.erase(seg.begin() + 1);
    for (int i = 2; i < int(seg.size()) - 1; ++i) {
        if (seg[i] - seg[i - 1] < p.min_length) {
            seg.erase(seg.begin() + (seg[i - 1] - seg[i - 2] <= seg[i + 1] - seg[i] ? i - 1 : i));
            --i;
        }
    }
    if (seg.size() > 2 && seg.back() - seg[seg.size() - 2] < p.min_length) seg.erase(seg.end() - 2);
    first = 0;
    for (int i = 1; i < int(seg.size()) - 1; ++i) {
        if (sbic_score(m, first, seg[i + 1], first + seg[i] - seg[i - 1], p.cpw, false) > 0.0f) {
            seg.erase(seg.begin() + i);
            --i;
        } else {
            first = seg[i] + 1;
        }
    }
    if (seg.back() != frames - 1) seg.push_back(frames - 1);
    return seg;
}

std::vector<int> sbic_retry(const FeatureMatrix& m, float end, int sample_rate) {
    SbicParams p;
    p.min_length = (sample_rate >> 10) * 6;
    const int high = int(double(end) / 180.0 * 10.0);
    const int low = int(double(end) / 180.0 * 6.0);
    float up = 2.0f;
    float down = 0.5f;
    std::vector<int> result;
    for (int attempt = 0; attempt < 3; ++attempt) {
        result = sbic_compute(m, p);
        if (int(result.size()) > high && attempt < 2) {
            p.cpw = float(double(up) * p.cpw);
            down = 0.75f;
        } else if (int(result.size()) < low && attempt < 2) {
            p.cpw = float(double(down) * p.cpw);
            up = 1.5f;
        } else {
            break;
        }
    }
    return result;
}

std::vector<Section> section_times(const std::vector<int>& seg, int sample_rate,
                                   float end, float first_beat) {
    std::vector<Section> out;
    for (int i : seg) {
        const float t = float(1024.0 / double(float(sample_rate)) * i);
        if (t >= 12.5 && double(t) <= double(end) - 10.0) {
            out.push_back(Section{float(double(t) - first_beat), 0.5f, 0});
        }
    }
    out.insert(out.begin(), Section{0.0f, 0.5f, 0});
    return out;
}

void measure_beat_transients(AnalysisState& a) {
    for (auto& beat : a.beats) {
        const int start = rms_frame(float(double(beat.time) + a.first_beat), 44100, 256) - 3;
        float value = 0.0f;
        float count = 0.0f;
        for (int i = start; i < start + 15; ++i) {
            if (i >= 0 && i < int(a.rms.size())) {
                value = float(double(value) + float(double(a.rms[i]) * a.rms[i]));
                ++count;
            }
            // The division and square root occur inside the loop in original IL.
            if (count > 0.0f) value = float(double(value) / count);
            value = float(std::sqrt(value));
        }
        beat.transient = value;
    }
}

void normalise_beat_transients(AnalysisState& a) {
    if (a.beats.empty()) return;
    auto mm = std::minmax_element(a.beats.begin(), a.beats.end(),
                                  [](const Beat& x, const Beat& y) { return x.transient < y.transient; });
    const float low = mm.first->transient;
    const float range = float(double(mm.second->transient) - low);
    for (auto& beat : a.beats) {
        beat.transient = float(double(beat.transient) - low);
        if (range > 0.0f) beat.transient = float(double(beat.transient) / range);
        beat.transient = std::clamp(beat.transient, 0.0f, 1.0f);
    }
}

int estimate_bar_grid(const AnalysisState& a) {
    float best = 0.0f;
    int phase = 0;
    const int n = int(a.beats.size());
    for (int p = 0; p < 4; ++p) {
        int count = 0;
        int hits = 0;
        std::size_t section = 1;
        float changes = 0.0f;
        float alignment = 0.0f;
        for (int i = p; i < n - 4; i += 4) {
            const int prev = i - 4;
            if (prev < 0 || prev + 7 >= n) continue;
            float cur = 0.0f;
            float old = 0.0f;
            for (int k = 0; k < 4; ++k) {
                const float x = a.beats[i + k].transient;
                const float y = a.beats[prev + k].transient;
                cur = float(double(cur) + float(double(x) * x));
                old = float(double(old) + float(double(y) * y));
            }
            const float delta = float(double(cur) - old);
            changes = float(double(changes) + float(double(delta) * delta));
            ++count;
            const float now = a.beats[i].time;
            const float before = a.beats[prev].time;
            const float half = float(double(now) - a.beats[i - 1].time) * 0.5f;
            if (now > before) {
                while (section < a.sections.size() && a.sections[section].start < now) {
                    const float s = a.sections[section++].start;
                    const float dist = std::min(std::abs(float(double(before) - s)),
                                                std::abs(float(double(now) - s)));
                    const float ratio = float(double(dist) / half);
                    alignment = float(double(alignment) + std::clamp(ratio, 0.0f, 1.0f));
                    ++hits;
                }
            }
        }
        float score = float(double(changes) / float(count));
        if (hits) score = float(double(score) + 0.5 * std::clamp(float(1.0 - float(double(alignment) / hits)), 0.0f, 1.0f));
        if (!p) score *= 1.1f;
        if (score > best) {
            best = score;
            phase = p;
        }
    }
    return phase;
}

void analyse_bars(AnalysisState& a) {
    if (a.beats.empty()) return;
    measure_beat_transients(a);
    normalise_beat_transients(a);
    a.first_bar = estimate_bar_grid(a);
}

void snap_sections_to_bars(AnalysisState& a) {
    if (a.time_signature <= 0 || a.first_bar < 0) {
        throw std::invalid_argument("invalid bar grid");
    }
    for (std::size_t s = 1; s < a.sections.size(); ++s) {
        float best = -1.0f;
        float time = -1.0f;
        int index = -1;
        for (int i = a.first_bar; i < int(a.beats.size()); i += a.time_signature) {
            const float dist = std::abs(float(double(a.beats[i].time) - a.sections[s].start));
            if (best < 0.0f || dist < best) {
                best = dist;
                time = a.beats[i].time;
                index = i;
            }
        }
        a.sections[s].start = time;
        a.sections[s].beat = index;
    }
}

void measure_section_loudness(AnalysisState& a, int sample_rate, int rms_hop) {
    if (a.rms.empty()) return;
    if (sample_rate <= 0 || rms_hop <= 0) {
        throw std::invalid_argument("invalid RMS timing");
    }
    float low = 0.0f;
    float high = 0.0f;
    for (std::size_t i = 0; i < a.sections.size(); ++i) {
        const float finish = i + 1 < a.sections.size()
                                 ? float(double(a.sections[i + 1].start) + a.first_beat)
                                 : a.end;
        const float v = interval_rms(a.rms, float(double(a.sections[i].start) + a.first_beat),
                                     finish, sample_rate, rms_hop);
        a.sections[i].loudness = v;
        if (!i) {
            low = high = v;
        } else {
            low = std::min(low, v);
            high = std::max(high, v);
        }
    }
    if (a.sections.size() <= 1) return;
    const float width = float(double(std::max(high, 0.3f)) - low);
    const float top = float((double(high) - low) / width);
    std::sort(a.sections.begin(), a.sections.end(),
              [](const Section& x, const Section& y) { return x.loudness < y.loudness; });
    for (std::size_t i = 0; i < a.sections.size(); ++i) {
        a.sections[i].loudness = float(double(float(double(float(i)) / float(a.sections.size() - 1))) * top);
    }
    std::sort(a.sections.begin(), a.sections.end(),
              [](const Section& x, const Section& y) { return x.beat < y.beat; });
}

void measure_beat_span_volumes(AnalysisState& a) {
    if (a.rms.empty()) return;
    float low = 0.0f;
    float high = 0.0f;
    for (std::size_t i = 0; i < a.beats.size(); ++i) {
        const float finish = i + 1 < a.beats.size()
                                 ? float(double(a.beats[i + 1].time) + a.first_beat)
                                 : a.end;
        const float v = interval_rms(a.rms, float(double(a.beats[i].time) + a.first_beat),
                                     finish, 44100, 256);
        a.beats[i].span = v;
        if (!i) {
            low = high = v;
        } else {
            low = std::min(low, v);
            high = std::max(high, v);
        }
    }
    const float range = float(double(std::max(high, 0.3f)) - low);
    for (auto& b : a.beats) b.span = float((double(b.span) - low) / range);
}

std::vector<float> write_bars(const AnalysisState& a) {
    if (a.time_signature <= 0 || a.first_bar < 0) {
        throw std::invalid_argument("invalid bar grid");
    }
    std::vector<float> out;
    for (int i = a.first_bar; i < int(a.beats.size()); i += a.time_signature) {
        out.push_back(a.beats[i].time);
    }
    return out;
}

} // namespace rr::recovered::trackgen
