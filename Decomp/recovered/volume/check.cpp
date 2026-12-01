// Host harness: feed ffmpeg channel-zero, 44100 Hz, little-endian f32 on stdin.
#include "../managed/analysis_volume.cpp"
#include <cstdio>
#include <iostream>
#include <iomanip>
#include <iterator>
#include <cstring>
using namespace recovered_volume;
struct Probe : Algorithms {
    std::vector<float> frame_rms(const std::vector<float>& pcm) override {
        std::vector<float> result;
        constexpr int size=11025, hop=256;
        for (long center=0; center < static_cast<long>(pcm.size()); center+=hop) {
            float sum=0;
            for (int j=0;j<size;++j) {
                long p=center-size/2+j;
                float x=p>=0 && p<static_cast<long>(pcm.size()) ? pcm[p] : 0;
                sum += x*x;
            }
            result.push_back(std::sqrt(sum/size));
        }
        return result;
    }
    void fades(const std::vector<float>&,float,float,float,float,std::vector<Span>&,std::vector<Span>&) override {}
};
int main(int argc,char**argv) {
    if(argc!=4) { std::cerr<<"usage: check expected_start expected_end expected_raw_duration < pcm.f32\n"; return 2; }
    std::vector<float> pcm; float x;
    while(std::fread(&x,sizeof x,1,stdin)==1) pcm.push_back(x);
    size_t original=pcm.size(); Analysis a; a.raw_duration=static_cast<float>(static_cast<double>(original)/44100); Probe probe;
    analyse_volume(a,pcm,probe);
    std::cout<<std::setprecision(10)<<"samples="<<original<<" raw="<<a.raw_duration<<" raw_diff="<<a.raw_duration-std::stof(argv[3])<<" start="<<a.first_activity<<" start_diff="<<a.first_activity-std::stof(argv[1])<<" end="<<a.end<<" end_diff="<<a.end-std::stof(argv[2])<<" kept="<<pcm.size()<<" removed="<<original-pcm.size()<<" rms_frames="<<a.rms.size()<<'\n';
}
