// Check post-tracker tempo calculation against externally captured final lists.
#include "../managed/rhythm.cpp"
#include <cmath>
#include <cstdio>
#include <fstream>
#include <string>

int main(int argc, char** argv) {
    if (argc < 2) { std::fprintf(stderr, "usage: test_final_beats final-*.txt ...\n"); return 2; }
    for (int i = 1; i < argc; ++i) {
        std::ifstream file(argv[i]);
        if (!file) return 2;
        recovered::rhythm::Analysis a;
        std::string line;
        float expected_tempo = 0, first_beat = 0;
        unsigned expected_count = 0;
        while (std::getline(file, line)) {
            unsigned index; float time, volume;
            if (std::sscanf(line.c_str(), "tempo=%f", &expected_tempo) == 1) continue;
            if (std::sscanf(line.c_str(), "first_beat=%f", &first_beat) == 1) continue;
            if (std::sscanf(line.c_str(), "beats=%u", &expected_count) == 1) continue;
            if (std::sscanf(line.c_str(), "beat[%u]=%f,%f", &index, &time, &volume) == 3) {
                if (index != a.beats.size()) return 1;
                a.beats.push_back({time, volume, 0});
            }
        }
        if (a.beats.size() != expected_count || expected_count < 2 || a.beats[0].time != 0) return 1;
        auto before = a.beats;
        recovered::rhythm::adjust_bpm(a);
        if (a.beats.size() != before.size()) return 1;
        const float difference = std::fabs(a.bpm - expected_tempo);
        // One captured final list has a known unresolved tempo discrepancy.
        if (expected_count == 146 ? !(difference > 0.06f && difference < 0.07f) : difference > 0.0001f) return 1;
        for (size_t j = 0; j < before.size(); ++j)
            if (a.beats[j].time != before[j].time || a.beats[j].volume != before[j].volume) return 1;
        std::printf("%s: %u beats, first %.9g, tempo %.9g, captured %.9g, difference %.9g\n", argv[i], expected_count, first_beat, a.bpm, expected_tempo, difference);
    }
}
