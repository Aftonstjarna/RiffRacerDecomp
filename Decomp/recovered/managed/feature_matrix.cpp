// Behavioral reconstruction of gaAudioAnalysis.generateFeatureMatrix (0x06000EA8).
// This implementation specializes the original configurable pipeline to the
// 44.1 kHz, 2048/1024, eight-coefficient track-generation call.
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstddef>
#include <vector>

namespace feature_matrix {
constexpr int N=2048, H=1024, B=40, C=8;
constexpr double pi=3.14159265358979323846;
struct Matrix { std::size_t frames, analysed; std::vector<float> values; };
static double mel(double f) { return 1127.01048*std::log1p(f/700.0); }
static double hz(double m) { return 700.0*std::expm1(m/1127.01048); }
Matrix generate(const std::vector<float>& audio) {
  Matrix result{audio.size()/H+5, (audio.empty() ? 0 : (audio.size()+H-1)/H+1), {}};
  result.values.assign(C*result.frames, 0.0f);
  std::array<float,N> window{}; double sum=0;
  for(int i=0;i<N;++i) { window[i]=float(.44959-.49364*std::cos(2*pi*i/(N-1))+.05677*std::cos(4*pi*i/(N-1))); sum+=std::abs(window[i]); }
  for(auto& w:window) w=float(w*(2.0/sum));
  std::array<std::array<double,N/2+1>,B> weights{};
  std::array<double,B+2> points{};
  for(int i=0;i<B+2;++i) points[i]=hz(mel(11000)*i/(B+1));
  for(int b=0;b<B;++b) {
    double s=0; int first=int(points[b]/(44100.0/N)+.5), last=int(points[b+2]/(44100.0/N)+.5);
    for(int j=first;j<last;++j) { double f=j*(44100.0/N), w=0;
      if(f>=points[b] && f<points[b+1]) w=(mel(f)-mel(points[b]))/(mel(points[b+1])-mel(points[b]));
      else if(f>=points[b+1] && f<points[b+2]) w=(mel(points[b+2])-mel(f))/(mel(points[b+2])-mel(points[b+1]));
      weights[b][j]=w; s+=w;
    }
    for(auto& w:weights[b]) w/=s;
  }
  std::array<std::array<double,B>,C> dct{};
  for(int k=0;k<C;++k) for(int j=0;j<B;++j) dct[k][j]=(k?std::sqrt(2.0/B):std::sqrt(1.0/B))*std::cos(pi*k*(j+.5)/B);
  for(std::size_t frame=0;frame<result.analysed;++frame) {
    std::array<std::complex<double>,N> x{};
    for(int i=0;i<N;++i) { auto pos=static_cast<long long>(frame)*H-H+i; if(pos>=0 && static_cast<std::size_t>(pos)<audio.size()) x[i]=float(audio[pos]*window[i]); }
    for(unsigned i=1,j=0;i<N;++i) { unsigned bit=N/2; for(;j&bit;bit>>=1) j^=bit; j^=bit; if(i<j) std::swap(x[i],x[j]); }
    for(int len=2;len<=N;len*=2) { auto step=std::polar(1.0,-2*pi/len); for(int i=0;i<N;i+=len) { std::complex<double> w=1; for(int j=0;j<len/2;++j) { auto u=x[i+j], v=x[i+j+len/2]*w; x[i+j]=u+v; x[i+j+len/2]=u-v; w*=step; } } }
    std::array<double,B> db{};
    for(int b=0;b<B;++b) { double energy=0; for(int j=0;j<=N/2;++j) energy+=weights[b][j]*std::norm(x[j]); db[b]=energy<1e-9 ? -180 : 20*std::log10(energy); }
    for(int k=0;k<C;++k) { double v=0; for(int j=0;j<B;++j) v+=dct[k][j]*db[j]; result.values[k*result.frames+frame]=float(v); }
  }
  return result;
}
}
