#include "../managed/rhythm.cpp"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>
#include <zlib.h>
using namespace recovered::rhythm;
static unsigned u32(const unsigned char* p) { return p[0] | unsigned(p[1])<<8 | unsigned(p[2])<<16 | unsigned(p[3])<<24; }
int main(int argc, char** argv) {
    Analysis a; a.bpm = 90; a.beats = {{1, 4, 5}, {2, 6, 7}, {3, 8, 9}};
    adjust_bpm(a); assert(a.bpm == 120 && a.beats.size() == 6 && a.beats.back().time == 3.5f && a.beats[0].volume == 0);
    Analysis b; TrackerOutput t; t.bpm = 150; t.ticks = {0.1f, 0.4f, 0.8f};
    apply_tracker_output(b, t, 0.2f); assert(b.first_beat == 0.4f && b.beats.size() == 2 && b.beats[0].time == 0 && get_beat_span(b) == 0.4f);
    if (argc != 2) { std::fprintf(stderr, "usage: test_rhythm captured-DAT\n"); return 2; }
    std::ifstream f(argv[1], std::ios::binary); std::string raw((std::istreambuf_iterator<char>(f)), {});
    if (raw.size() < 20) return 2;
    auto p = reinterpret_cast<const unsigned char*>(raw.data()); unsigned summary = u32(p+4), compressed = u32(p+8), size = u32(p+16);
    if (size > 10000000 || 20ull + summary + compressed > raw.size()) return 2;
    std::string json(size, '\0'); uLongf n = size;
    if (uncompress(reinterpret_cast<Bytef*>(&json[0]), &n, p+20+summary, compressed) != Z_OK) return 2;
    auto pos = json.find("\"beats\""); if (pos == std::string::npos) return 2;
    pos = json.find('[', pos) + 1; Analysis sample; sample.bpm = 150.18630981445313f;
    while (pos < json.size()) {
        while (pos < json.size() && (json[pos] == ' ' || json[pos] == '\n' || json[pos] == '\r' || json[pos] == ',')) ++pos;
        if (json[pos] == ']') break;
        char* end; float value = std::strtof(json.c_str()+pos, &end); if (end == json.c_str()+pos) return 2;
        sample.beats.push_back({value, 0, 0}); pos = end - json.c_str();
    }
    assert(sample.beats.size() == 468); auto before = sample.beats; adjust_bpm(sample);
    assert(std::fabs(sample.bpm - 150.00567626953125f) < 0.00002f);
    assert(sample.beats.size() == before.size());
    for (size_t i=0; i<before.size(); ++i) assert(sample.beats[i].time == before[i].time);
    std::printf("LiSA DAT: %zu beats retained, BPM %.9g, span %.9g\n", sample.beats.size(), sample.bpm, get_beat_span(sample));
}
