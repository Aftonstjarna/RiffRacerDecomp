#include "../managed/volume_bars.cpp"
#include <cassert>
#include <cmath>
#include <fstream>
#include <iostream>
#include <string>
#include <sstream>
using namespace track_volume;
int main(int argc, char** argv) {
    if (argc == 2 && std::string(argv[1]) == "--grid") {
        Analysis grid; int n, m; std::cin >> n >> grid.first_bar >> grid.time_signature >> m;
        for (int i = 0; i < n; ++i) { float x; std::cin >> x; grid.beats.push_back({x}); }
        auto actual = write_bars(grid);
        if (actual.size() != size_t(m)) return 1;
        for (float x : actual) { float expected; std::cin >> expected; if (x != expected) return 1; }
        return std::cin ? 0 : 1;
    }
    Analysis tie; tie.beats = {{0},{1},{2},{3},{4},{5},{6},{7},{8}};
    tie.sections = {{0,0,0},{2,0,99},{6,0,99}};
    snap_sections_to_bars(tie);
    assert(tie.sections[1].start == 0 && tie.sections[1].beat == 0);
    assert(tie.sections[2].start == 4 && tie.sections[2].beat == 4);
    Analysis rank; rank.rms.assign(700, .1f);
    for (int i = 172; i < 345; ++i) rank.rms[i] = .2f;
    for (int i = 345; i < 517; ++i) rank.rms[i] = .4f;
    rank.sections = {{0,0,0},{1,0,1},{2,0,2}}; rank.end = 3;
    measure_section_loudness(rank);
    assert(std::abs(rank.sections[0].loudness) < 1e-6f);
    assert(std::abs(rank.sections[1].loudness - .5f) < 1e-6f);
    assert(std::abs(rank.sections[2].loudness - 1.f) < 1e-6f);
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
    const float levels[] = {0, 4.f/6, 1, 3.f/6, 2.f/6, 5.f/6, 1.f/6};
    for (size_t i = 0; i < capture.sections.size(); ++i)
        assert(std::abs(capture.sections[i].loudness - levels[i]) < 1e-6f);
    auto before = capture.sections;
    snap_sections_to_bars(capture);
    assert(write_bars(capture).size() == 117);
    for (size_t i = 0; i < before.size(); ++i) {
        assert(std::abs(before[i].start - capture.sections[i].start) < .00001f);
        assert(before[i].beat == capture.sections[i].beat);
    }
    std::cout << "synthetic checks and captured grid: 468 beats, 117 bars, 7 section starts\n";
}
