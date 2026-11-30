#include "../managed/volume_bars.cpp"
#include <cassert>
#include <cmath>
#include <fstream>
#include <iostream>
#include <string>
using namespace track_volume;
int main(int argc, char** argv) {
    Analysis a;
    a.rms.assign(1000, .2f);
    a.beats = {{0}, {1}, {2}, {3}, {4}, {5}, {6}, {7}};
    a.sections = {{0,0,0}, {4.1f,0,0}};
    a.end = 5; a.first_bar = 0;
    snap_sections_to_bars(a);
    assert(a.sections[1].beat == 4 && a.sections[1].start == 4);
    measure_beat_span_volumes(a);
    assert(std::abs(a.beats[0].span - (2.f/3.f)) < 0.00001f);
    assert(write_bars(a).size() == 2);
    if (argc != 2) { std::cerr << "supply captured final dump\n"; return 2; }
    std::ifstream f(argv[1]); if (!f) return 2;
    Analysis capture; std::string line;
    while (std::getline(f,line)) {
        float x, y; int i;
        if (std::sscanf(line.c_str(), "first_bar=%d", &i) == 1) capture.first_bar = i;
        else if (std::sscanf(line.c_str(), "time_signature=%d", &i) == 1) capture.time_signature = i;
        else if (std::sscanf(line.c_str(), "beat[%d]=%f,%f", &i, &x, &y) == 3) capture.beats.push_back({x,0,y});
        else if (std::sscanf(line.c_str(), "section[%d]=%f,%f", &i, &x, &y) == 3) {
            int beat = 0; float ignored1, ignored2;
            if (std::sscanf(line.c_str(), "section[%d]=%f,%f,%d", &i, &ignored1, &ignored2, &beat) != 4) return 3;
            capture.sections.push_back({x,y,beat});
        }
    }
    assert(capture.beats.size() == 468 && capture.sections.size() == 7);
    auto before = capture.sections;
    snap_sections_to_bars(capture);
    assert(write_bars(capture).size() == 117);
    for (size_t i = 0; i < before.size(); ++i) {
        assert(std::abs(before[i].start - capture.sections[i].start) < .00001f);
        assert(before[i].beat == capture.sections[i].beat);
    }
    std::cout << "synthetic checks and captured grid: 468 beats, 117 bars, 7 section starts\n";
}
