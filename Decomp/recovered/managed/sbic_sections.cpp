// Semantic reconstruction of Game.exe SBic and gaAudioAnalysis::analyse_sections.
// Evidence, scope and unresolved behavior: ../sbic/PROVENANCE.md.
#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <vector>

namespace recovered_sbic {
struct Matrix { int rows, frames; std::vector<float> data; };
struct Params { int size1=300, inc1=60, size2=160, inc2=16, min_length=258; float cpw=5; };
static float logdet(const Matrix& m, int first, int last) {
  const int n=last-first+1;
  float z=float(1.0/double(n)), zz=z*z, result=0;
  for(int row=0;row<m.rows;++row) {
    float sum=0, squares=0;
    for(int i=first;i<=last;++i) { float x=m.data[row*m.frames+i]; sum+=x; squares+=x*x; }
    float variance=squares*z-sum*sum*zz;
    result += variance>1e-5 ? float(std::log(double(variance))) : -5.0f;
  }
  return result;
}
static float score(const Matrix& m,int first,int last,int split,float cpw,bool search) {
  int n=last-first+1, n1=split-first+1, n2=n-n1;
  float total=logdet(m,first,last), a=logdet(m,first,split), b=logdet(m,split+1,last);
  float penalty=float(std::log(double(float(n))))*float(2*m.rows)*cpw;
  float left=search ? float(n1) : float(n1-1);
  float right=search ? float(n2) : float(n2+1);
  return float(double((right*b+left*a-float(n)*total)+penalty)*0.5);
}
static int find_change(const Matrix& m,int first,int last,int inc,float cpw) {
  int n=last-first+1, best=0; float min=std::numeric_limits<float>::max();
  float total=logdet(m,first,last), penalty=float(std::log(double(float(n))))*float(2*m.rows)*cpw;
  for(int shift=inc-1;shift<n-inc;shift+=inc) {
    int n1=shift+1,n2=n-n1;
    float a=logdet(m,first,first+shift),b=logdet(m,first+shift+1,last);
    float d=float(double((float(n2)*b+float(n1)*a-float(n)*total)+penalty)*0.5);
    if(d<min) { min=d; best=shift; }
  }
  return min<=0 ? first+best : 0;
}
std::vector<int> compute(const Matrix& m, Params p) {
  if(m.frames<2 || m.rows<1 || m.data.size()!=size_t(m.rows)*m.frames || p.size1<1 || p.inc1<1 || p.size2<1 || p.inc2<1) throw std::invalid_argument("invalid SBic input");
  if(m.frames<=p.min_length-1) return {0,m.frames-1};
  std::vector<int> seg; int first=0,last=-1;
  while(last<m.frames-1) {
    last=std::min(last+p.size1,m.frames-1);
    int hit=find_change(m,first,last,p.inc1,p.cpw);
    if(hit) { seg.push_back(hit); first=hit+p.inc1; last=first-1; }
  }
  for(int i=0;i<int(seg.size());++i) {
    first=std::max(0,seg[i]-p.size2/2); last=std::min(first+p.size2-1,m.frames-1);
    int hit=find_change(m,first,last,p.inc2,p.cpw);
    if(hit) { int prev=i?seg[i-1]:0, next=i+1<int(seg.size())?seg[i+1]:m.frames-1;
      if(hit<prev || hit>next) { seg.erase(seg.begin()+i); --i; } else seg[i]=hit;
    }
  }
  seg.insert(seg.begin(),0); seg.push_back(m.frames-1);
  if(seg.size()==2) return seg;
  while(seg.size()>1 && seg[1]<p.min_length) seg.erase(seg.begin()+1);
  for(int i=2;i<int(seg.size())-1;++i) if(seg[i]-seg[i-1]<p.min_length) {
    seg.erase(seg.begin()+(seg[i-1]-seg[i-2]<=seg[i+1]-seg[i] ? i-1 : i)); --i;
  }
  if(seg.size()>2 && seg.back()-seg[seg.size()-2]<p.min_length) seg.erase(seg.end()-2);
  first=0;
  for(int i=1;i<int(seg.size())-1;++i) {
    if(score(m,first,seg[i+1],first+seg[i]-seg[i-1],p.cpw,false)>0) {seg.erase(seg.begin()+i); --i;}
    else first=seg[i]+1;
  }
  if(seg.back()!=m.frames-1) seg.push_back(m.frames-1);
  return seg;
}
std::vector<int> retry(const Matrix& m,float end,int sample_rate) {
  Params p; p.min_length=(sample_rate>>10)*6;
  const int high=int(double(end)/180*10), low=int(double(end)/180*6);
  float up=2,down=.5f; std::vector<int> result;
  for(int attempt=0;attempt<3;++attempt) {
    result=compute(m,p);
    if(int(result.size())>high && attempt<2) {p.cpw=float(double(up)*p.cpw); down=.75f;}
    else if(int(result.size())<low && attempt<2) {p.cpw=float(double(down)*p.cpw); up=1.5f;}
    else break;
  }
  return result;
}
struct Section { float start; float loudness; int beat_index; };
std::vector<Section> section_times(const std::vector<int>& seg, int sample_rate,float end,float first_beat) {
  std::vector<Section> out;
  for(int i:seg) { float t=float(1024.0/double(float(sample_rate))*i); if(t>=12.5 && double(t)<=double(end)-10.0) out.push_back({float(double(t)-first_beat),.5f,0}); }
  out.insert(out.begin(),{0,.5f,0}); return out;
}
// Tokens 0x06000EC1 and 0x06000EC2, called after analyse_sections.
void snap_to_bars(std::vector<Section>& sections,const std::vector<float>& beats,int first_bar,int beats_per_bar) {
  if(first_bar<0 || beats_per_bar<=0) throw std::invalid_argument("invalid bar grid");
  for(size_t i=1;i<sections.size();++i) {
    float distance=-1, time=-1; int index=-1;
    for(int j=first_bar;j<int(beats.size());j+=beats_per_bar) {
      float d=std::abs(float(double(beats[j])-sections[i].start));
      if(distance<0 || d<distance) {distance=d; time=beats[j]; index=j;}
    }
    sections[i].start=time; sections[i].beat_index=index;
  }
}
void measure_loudness(std::vector<Section>& sections,const std::vector<float>& rms,
                      float first_beat,float end,int sample_rate,int rms_hop) {
  if(rms.empty()) return;
  if(sample_rate<=0 || rms_hop<=0) throw std::invalid_argument("invalid RMS timing");
  auto frame=[&](float t) {return int(std::floor(float(double(float(sample_rate))*t/float(rms_hop))+.5f));};
  float minimum=0,maximum=0;
  for(size_t i=0;i<sections.size();++i) {
    float start=float(double(first_beat)+sections[i].start);
    float finish=i+1<sections.size()?float(double(first_beat)+sections[i+1].start):end;
    int a=frame(start), b=std::min(frame(finish),int(rms.size()));
    if(a<0) throw std::out_of_range("negative RMS frame");
    float sum=0,count=0;
    for(int j=a;j<b;++j) {float x=rms[j]; sum+=float(double(x)*x); count+=1;}
    float value=count ? float(std::sqrt(float(double(sum)/count))) : 0;
    sections[i].loudness=value;
    if(!i) minimum=maximum=value; else {minimum=std::min(minimum,value);maximum=std::max(maximum,value);}
  }
  if(sections.size()<=1) return;
  float width=float(double(std::max(.3f,maximum))-minimum);
  float high=float((double(maximum)-minimum)/width);
  std::sort(sections.begin(),sections.end(),[](const Section& a,const Section& b){return a.loudness<b.loudness;});
  for(size_t i=0;i<sections.size();++i) sections[i].loudness=float(double(float(double(float(i))/float(sections.size()-1)))*high);
  std::sort(sections.begin(),sections.end(),[](const Section& a,const Section& b){return a.beat_index<b.beat_index;});
}

}
