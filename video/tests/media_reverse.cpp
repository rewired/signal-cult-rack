// Standalone benchmark. Pass the path to a seekable clip of at least 9 seconds (27 with optional full argument).
#include "media_player.hpp"
#include <iostream>
using namespace video;
using namespace std::chrono;
int main(int argc, char** argv) {
 if(argc<2)return 2;
 MediaPlayer player;
 player.setPlayhead(0,true,.05f,.95f);
 player.restore(argv[1],true,true,true);
 for(int i=0;i<1000&&!player.snapshot().frame;i++)std::this_thread::sleep_for(milliseconds(5));
 auto s=player.snapshot();
 if(!s.frame || s.seconds<(argc>2 ? 27 : 9)){std::cerr<<s.error<<" duration "<<s.seconds;return 3;}
 std::cout<<"preview "<<s.frame->size.width<<"x"<<s.frame->size.height<<"\n";
 const int fps=24,n=(argc>2 ? 24 : 8)*fps;
 const float end=.05f+float(n/fps/s.seconds);
 auto time=steady_clock::now();
 int late=0,stale=0;
 double worst=0,last=-1;
 for(int i=0;i<=2*n;i++){
  float progress=float(n-std::abs(i-n))/n;
  player.setPlayhead(progress,true,.05f,end);
  std::this_thread::sleep_until(time+microseconds((i+1)*1000000LL/fps));
  s=player.snapshot();
  if(!s.error.empty()){std::cerr<<s.error;return 4;}
  if(i>n){
   double lag=std::abs(.05f+(end-.05f)*progress-s.playhead)*s.seconds;
   late+=lag>.03;
   stale+=last==s.playhead;
   worst=std::max(lag,worst);
  }
  last=s.playhead;
 }
 std::cout<<"reverse frames "<<n<<" late "<<late<<" stale "<<stale<<" worst lag (s) "<<worst<<"\n";
 // Replay a captured reverse selection through the original-resolution decoder.
 MediaSelection selection;
 s.timeline->read(selection);
 MediaDecoder replay;
 std::string error;
 if(!replay.open(argv[1],error) || !replay.seek(milliseconds(selection.first.originMs),error))return 6;
 ClipFrame full;
 for(unsigned i=0;i<=selection.first.index;i++) full=replay.next(error);
 if(!full.pixels || !(full.pixels->size==s.frame->sourceSize())
    || std::abs(duration<double>(full.timestamp).count()-s.timestamp)>.001)return 7;
 std::cout<<"replay "<<full.pixels->size.width<<"x"<<full.pixels->size.height<<"\n";
 // Free playback should turn twice without an external playhead.

 player.setPlayhead(-1,false,.05f,.05f+float(.75/s.seconds));
 int turns=0;
 double previous=-1;
 bool back=false;
 for(int i=0;i<350 && turns<2;i++){
  std::this_thread::sleep_for(milliseconds(10));
  double head=player.snapshot().playhead;
  if(previous>=0 && head!=previous && (head<previous)!=back){
   back=!back;
   ++turns;
  }
  previous=head;
 }
 std::cout<<"free turns "<<turns<<"\n";
 return late>n/10 || turns!=2 ? 5 : 0;
}
