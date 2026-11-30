#include "../managed/sbic_sections.cpp"
#include <fstream>
#include <iostream>
int main(int argc,char** argv) {
  if(argc<3) {std::cerr<<"usage: test_sbic matrix.f32 frames [cpw ...]\n";return 2;}
  recovered_sbic::Matrix m{8,std::stoi(argv[2]),{}}; m.data.resize(size_t(m.rows)*m.frames);
  std::ifstream f(argv[1],std::ios::binary); f.read(reinterpret_cast<char*>(m.data.data()),m.data.size()*sizeof(float));
  if(!f || f.peek()!=EOF) {std::cerr<<"invalid matrix file\n"; return 2;}
  std::vector<float> weights; for(int i=3;i<argc;++i) weights.push_back(std::stof(argv[i])); if(weights.empty()) weights={5.f,10.f,7.5f};
  for(float cpw : weights) {recovered_sbic::Params p; p.cpw=cpw; auto s=compute(m,p); std::cout<<cpw<<":"; for(int x:s) std::cout<<" "<<x; std::cout<<"\n";}
}
