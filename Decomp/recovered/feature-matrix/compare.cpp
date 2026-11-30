#include "../managed/feature_matrix.cpp"
#include <cstdio>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <vector>
static std::vector<float> read(const char* path) {
 std::ifstream f(path,std::ios::binary|std::ios::ate); if(!f) throw std::runtime_error(path);
 auto n=f.tellg(); if(n<0 || n%4) throw std::runtime_error("invalid float32 file");
 std::vector<float> v(static_cast<std::size_t>(n)/4); f.seekg(0); f.read(reinterpret_cast<char*>(v.data()),n); if(!f) throw std::runtime_error("short read"); return v;
}
int main(int argc,char** argv) {
 if(argc!=3) { std::fprintf(stderr,"usage: compare mono-f32 oracle-f32\n"); return 2; }
 auto audio=read(argv[1]); auto expected=read(argv[2]); auto m=feature_matrix::generate(audio);
 if(expected.size()!=m.values.size()) { std::fprintf(stderr,"matrix dimensions differ: %zu vs %zu\n",m.values.size(),expected.size()); return 2; }
 double max=0, total=0, tail=0; for(int k=0;k<feature_matrix::C;++k) for(std::size_t i=0;i<m.frames;++i) { double d=std::abs(double(m.values[k*m.frames+i])-expected[k*m.frames+i]); if(i<m.analysed) { max=std::max(max,d); total+=d; } else tail=std::max(tail,d); }
 std::printf("samples=%zu frames=%zu analysed=%zu max=%.9g mean=%.9g tail_max=%.9g\n",audio.size(),m.frames,m.analysed,max,total/(m.analysed*feature_matrix::C),tail); return max<=1e-3 && tail==0 ? 0:1;
}
