// Isolated 5 s UHD HEVC Main 10 fixture with 48 kHz stereo. No audio device.
#include "media_player.hpp"
#include "clip_audio.hpp"
#include <iostream>
using namespace video;
using namespace std::chrono;
int main(int argc,char** argv){
	if(argc!=2)return 2;
	for(std::string mode:{"free","trim","clock","audio","4","6","hardware","ping"}){
		MediaPlayer player;
		ClipAudio audio;
		bool timed=mode=="clock" || mode=="audio";
		bool trimmed=mode=="trim" || mode=="clock";
		float low=trimmed?.2f:0.f, high=trimmed?.8f:1.f;
		player.configureDecoder(true,mode=="hardware",mode=="4"?4:mode=="6"?6:0);
		player.setPlayhead(timed?0.f:-1.f,false,low,high,timed);
		player.restore(argv[1],true,true,mode=="ping");
		audio.start(argv[1]);
		audio.prefetchLoop(0.);
		ClipAudio::Sample sample;
		int tries=0;
		while(!player.snapshot().frame || !audio.read(0,sample)){
			if(++tries>1500){std::cerr<<mode<<" "<<player.snapshot().error<<"\n";return 3;}
			std::this_thread::sleep_for(milliseconds(4));
		}
		auto initial=player.snapshot();
		if(!initial.frame->planar() || initial.frame->size.width!=(mode=="ping"?1280:3840))return 4;
		const auto period=double(high-low)*5.;
		auto start=steady_clock::now(),last=start;
		double previous=initial.timestamp,gap=0;
		int misses=0,turns=0;
		auto decoded=player.upload->decoded.load();
		for(int i=0;i<288000;i+=256){
			const double time=i/48000.;
			std::this_thread::sleep_until(start+duration<double>(time));
			if(timed)player.setPlayhead(float(std::fmod(time,period)/period),false,low,high,true);
			for(int j=0;j<256;j++)if(!audio.read(((i+j)%240000)/48000.,sample))++misses;
			auto s=player.snapshot();
			if(!s.error.empty()){std::cerr<<s.error<<"\n";return 5;}
			if(s.timestamp!=previous){
				auto now=steady_clock::now();
				if(previous-s.timestamp>1.){
					++turns;
					gap=duration<double,std::milli>(now-last).count();
				}
				last=now;
				previous=s.timestamp;
			}
		}
		std::cout<<mode<<" format "<<initial.frame->format<<" fps "<<(player.upload->decoded-decoded)/6.
			<<" missing audio samples "<<misses<<" wraps "<<turns<<" primed "<<player.upload->prepared
			<<" seam ms "<<gap<<std::endl;
		if(mode!="ping" && (!turns || !player.upload->prepared))return 6;
		if(misses)return 7;
	}
}
