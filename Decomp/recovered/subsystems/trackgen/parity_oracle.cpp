#include "../decode_worker/decode_worker.hpp"
#include "trackgen.hpp"

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

namespace {

using rr::recovered::AnalysisState;
using rr::recovered::Beat;
using rr::recovered::FeatureMatrix;
using rr::recovered::Section;
namespace trackgen = rr::recovered::trackgen;
namespace decode_worker = rr::recovered::decode_worker;

bool read_bytes(void* dst, std::size_t bytes) {
    if (bytes == 0) {
        return true;
    }
    return std::fread(dst, 1, bytes, stdin) == bytes;
}

bool write_bytes(const void* src, std::size_t bytes) {
    if (bytes == 0) {
        return true;
    }
    return std::fwrite(src, 1, bytes, stdout) == bytes;
}

template <typename T>
bool read_val(T& out) {
    return read_bytes(&out, sizeof(T));
}

template <typename T>
bool write_val(const T& val) {
    return write_bytes(&val, sizeof(T));
}

template <typename T>
bool read_vec(std::vector<T>& out, std::size_t count) {
    if (count > (64u * 1024u * 1024u)) {
        return false;
    }
    out.resize(count);
    return read_bytes(out.data(), count * sizeof(T));
}

template <typename T>
bool write_vec(const std::vector<T>& vec) {
    return write_bytes(vec.data(), vec.size() * sizeof(T));
}

int cmd_features() {
    std::uint32_t n = 0;
    if (!read_val(n)) {
        return 2;
    }
    std::vector<float> audio;
    if (!read_vec(audio, n)) {
        return 2;
    }
    const FeatureMatrix m = trackgen::generate_feature_matrix(audio);
    const std::uint32_t rows = static_cast<std::uint32_t>(m.rows);
    const std::uint32_t frames = static_cast<std::uint32_t>(m.frames);
    const std::uint32_t analysed = static_cast<std::uint32_t>(m.analysed);
    if (!write_val(rows) || !write_val(frames) || !write_val(analysed) || !write_vec(m.values)) {
        return 2;
    }
    return 0;
}

int cmd_sbic() {
    std::uint32_t rows = 0;
    std::uint32_t frames = 0;
    std::uint32_t analysed = 0;
    std::int32_t size1 = 0;
    std::int32_t inc1 = 0;
    std::int32_t size2 = 0;
    std::int32_t inc2 = 0;
    std::int32_t min_len = 0;
    float cpw = 0.0f;
    if (!read_val(rows) || !read_val(frames) || !read_val(analysed) || !read_val(size1) ||
        !read_val(inc1) || !read_val(size2) || !read_val(inc2) || !read_val(min_len) ||
        !read_val(cpw)) {
        return 2;
    }
    FeatureMatrix m;
    m.rows = rows;
    m.frames = frames;
    m.analysed = analysed;
    if (!read_vec(m.values, static_cast<std::size_t>(rows) * static_cast<std::size_t>(frames))) {
        return 2;
    }
    trackgen::SbicParams p{size1, inc1, size2, inc2, min_len, cpw};
    const std::vector<int> seg = trackgen::sbic_compute(m, p);
    const std::uint32_t out_n = static_cast<std::uint32_t>(seg.size());
    if (!write_val(out_n)) {
        return 2;
    }
    for (int v : seg) {
        const std::int32_t iv = static_cast<std::int32_t>(v);
        if (!write_val(iv)) {
            return 2;
        }
    }
    return 0;
}

int cmd_sbic_retry() {
    std::uint32_t rows = 0;
    std::uint32_t frames = 0;
    std::uint32_t analysed = 0;
    float end = 0.0f;
    std::int32_t sr = 0;
    if (!read_val(rows) || !read_val(frames) || !read_val(analysed) || !read_val(end) ||
        !read_val(sr)) {
        return 2;
    }
    FeatureMatrix m;
    m.rows = rows;
    m.frames = frames;
    m.analysed = analysed;
    if (!read_vec(m.values, static_cast<std::size_t>(rows) * static_cast<std::size_t>(frames))) {
        return 2;
    }
    const std::vector<int> seg = trackgen::sbic_retry(m, end, sr);
    const std::uint32_t out_n = static_cast<std::uint32_t>(seg.size());
    if (!write_val(out_n)) {
        return 2;
    }
    for (int v : seg) {
        const std::int32_t iv = static_cast<std::int32_t>(v);
        if (!write_val(iv)) {
            return 2;
        }
    }
    return 0;
}

int cmd_section_times() {
    std::uint32_t n = 0;
    if (!read_val(n)) {
        return 2;
    }
    std::vector<std::int32_t> raw_seg;
    if (!read_vec(raw_seg, n)) {
        return 2;
    }
    std::int32_t sr = 0;
    float end = 0.0f;
    float first_beat = 0.0f;
    if (!read_val(sr) || !read_val(end) || !read_val(first_beat)) {
        return 2;
    }
    std::vector<int> seg;
    seg.reserve(raw_seg.size());
    for (std::int32_t v : raw_seg) {
        seg.push_back(v);
    }
    const std::vector<Section> sec = trackgen::section_times(seg, sr, end, first_beat);
    const std::uint32_t out_n = static_cast<std::uint32_t>(sec.size());
    if (!write_val(out_n)) {
        return 2;
    }
    for (const Section& s : sec) {
        const std::int32_t beat = static_cast<std::int32_t>(s.beat);
        if (!write_val(s.start) || !write_val(s.loudness) || !write_val(beat)) {
            return 2;
        }
    }
    return 0;
}

int cmd_adjust_bpm() {
    float bpm = 0.0f;
    std::uint32_t n = 0;
    if (!read_val(bpm) || !read_val(n) || n > 1000000u) {
        return 2;
    }
    AnalysisState a;
    a.bpm = bpm;
    a.beats.reserve(n);
    for (std::uint32_t i = 0; i < n; ++i) {
        Beat b;
        if (!read_val(b.time) || !read_val(b.transient) || !read_val(b.span)) {
            return 2;
        }
        a.beats.push_back(b);
    }
    trackgen::adjust_bpm(a);
    const std::uint32_t out_n = static_cast<std::uint32_t>(a.beats.size());
    if (!write_val(a.bpm) || !write_val(out_n)) {
        return 2;
    }
    for (const Beat& b : a.beats) {
        if (!write_val(b.time) || !write_val(b.transient) || !write_val(b.span)) {
            return 2;
        }
    }
    return 0;
}

int cmd_bars_stage() {
    AnalysisState a;
    std::int32_t time_sig = 0;
    std::int32_t sr = 0;
    std::int32_t rms_hop = 0;
    std::uint32_t n_rms = 0;
    std::uint32_t n_beats = 0;
    std::uint32_t n_sec = 0;
    if (!read_val(a.first_beat) || !read_val(a.end) || !read_val(time_sig) || !read_val(sr) ||
        !read_val(rms_hop) || !read_val(n_rms)) {
        return 2;
    }
    a.time_signature = time_sig;
    if (!read_vec(a.rms, n_rms)) {
        return 2;
    }
    if (!read_val(n_beats)) {
        return 2;
    }
    std::vector<float> beat_times;
    if (!read_vec(beat_times, n_beats)) {
        return 2;
    }
    a.beats.reserve(n_beats);
    for (float t : beat_times) {
        Beat b;
        b.time = t;
        a.beats.push_back(b);
    }
    if (!read_val(n_sec)) {
        return 2;
    }
    std::vector<float> sec_starts;
    if (!read_vec(sec_starts, n_sec)) {
        return 2;
    }
    a.sections.reserve(n_sec);
    for (float s : sec_starts) {
        Section sec;
        sec.start = s;
        sec.loudness = 0.5f;
        sec.beat = 0;
        a.sections.push_back(sec);
    }

    trackgen::measure_beat_transients(a);
    trackgen::normalise_beat_transients(a);
    trackgen::analyse_bars(a);
    trackgen::snap_sections_to_bars(a);
    trackgen::measure_section_loudness(a, sr, rms_hop);
    trackgen::measure_beat_span_volumes(a);
    const std::vector<float> bars = trackgen::write_bars(a);

    const std::int32_t first_bar = static_cast<std::int32_t>(a.first_bar);
    const std::uint32_t out_beats = static_cast<std::uint32_t>(a.beats.size());
    const std::uint32_t out_sec = static_cast<std::uint32_t>(a.sections.size());
    const std::uint32_t out_bars = static_cast<std::uint32_t>(bars.size());
    if (!write_val(first_bar) || !write_val(out_beats)) {
        return 2;
    }
    for (const Beat& b : a.beats) {
        if (!write_val(b.time) || !write_val(b.transient) || !write_val(b.span)) {
            return 2;
        }
    }
    if (!write_val(out_sec)) {
        return 2;
    }
    for (const Section& s : a.sections) {
        const std::int32_t beat = static_cast<std::int32_t>(s.beat);
        if (!write_val(s.start) || !write_val(s.loudness) || !write_val(beat)) {
            return 2;
        }
    }
    if (!write_val(out_bars) || !write_vec(bars)) {
        return 2;
    }
    return 0;
}

int cmd_flac_ch0() {
    std::uint32_t n = 0;
    if (!read_val(n)) {
        return 2;
    }
    std::vector<std::int16_t> in;
    if (!read_vec(in, n)) {
        return 2;
    }
    const std::uint32_t byte_count = static_cast<std::uint32_t>(in.size() * sizeof(std::int16_t));
    std::vector<float> out((in.size() + 1u) / 2u, 0.0f);
    const std::uint32_t written = decode_worker::flac_channel_zero(in.data(), byte_count, out.data());
    out.resize(written);
    if (!write_val(written) || !write_vec(out)) {
        return 2;
    }
    return 0;
}

int cmd_resample_count() {
    std::uint32_t in_rate = 0;
    std::uint32_t out_rate = 0;
    std::uint32_t in_frames = 0;
    if (!read_val(in_rate) || !read_val(out_rate) || !read_val(in_frames) || in_rate == 0u) {
        return 2;
    }
    auto dec = std::make_unique<decode_worker::AudioDecoder>();
    const std::uint64_t step = (static_cast<std::uint64_t>(out_rate) << 15) / in_rate;
    dec->resample_step_q15 = static_cast<std::int32_t>(step);
    dec->resample_chunk_input_limit = 0x480;
    const std::int32_t out_count =
        decode_worker::audio_resample_output_count(dec.get(), static_cast<std::int32_t>(in_frames));
    if (!write_val(out_count)) {
        return 2;
    }
    return 0;
}

} // namespace

int main(int argc, char** argv) {
    if (argc != 2) {
        std::fprintf(stderr, "usage: trackgen-oracle <subcommand>\n");
        return 2;
    }
    const std::string cmd = argv[1];
    if (cmd == "features") {
        return cmd_features();
    }
    if (cmd == "sbic") {
        return cmd_sbic();
    }
    if (cmd == "sbic_retry") {
        return cmd_sbic_retry();
    }
    if (cmd == "section_times") {
        return cmd_section_times();
    }
    if (cmd == "adjust_bpm") {
        return cmd_adjust_bpm();
    }
    if (cmd == "bars_stage") {
        return cmd_bars_stage();
    }
    if (cmd == "flac_ch0") {
        return cmd_flac_ch0();
    }
    if (cmd == "resample_count") {
        return cmd_resample_count();
    }
    std::fprintf(stderr, "unknown subcommand: %s\n", cmd.c_str());
    return 2;
}
