// Isolated Rack host fixture: Media (id 1) directly connected to Recorder.
// Use a two-second 24 fps clip, then an SVG in separate runs.
if (std::getenv("SC_MEDIA_QA") && glfwGetCurrentContext()) {
	using namespace performance;
	auto dir=fs::u8path(asset::user("media-test"));
	if (!fs::exists(dir)) {
		fs::create_directory(dir);
		std::ofstream result(dir/"result.txt");
		try {
			auto* m=dynamic_cast<Media*>(APP->engine->getModule(1));
			check(m,"No Media");
			auto& player=m->player;
			auto waitFor=[&](auto ready) {
				for(int j=0;j<4000;j++) {
					auto s=player.snapshot();
					if(!s.error.empty()) throw std::runtime_error(s.error);
					if(ready(s)) return s;
					std::this_thread::sleep_for(std::chrono::milliseconds(5));
				}
				throw std::runtime_error("Media timeout");
			};
			auto initial=waitFor([](auto& s){return bool(s.frame);});
			#include "media_audio_qa.inc"
			if (initial.video) {
				for(int beat=0;beat<=128;beat++) {
					check(clipHead(clipPhase(beat,32,true))==1.-std::abs(beat%64-32)/32., "Clock turnaround");
					check(clipPhase(beat,32)==(beat%32)/32., "Legacy clock");
				}
				check(!initial.pingPong,"Legacy mode changed");
				// Rapid mode changes must leave the paused decoder responsive.
				for (int i=0; i<128; ++i) {
					player.togglePingPong();
					std::this_thread::yield();
					player.togglePingPong();
				}
				player.togglePingPong();
				auto* saved=m->dataToJson();
				Media restored;
				json_object_set_new(saved,"path",json_string(""));
				restored.dataFromJson(saved);
				json_decref(saved);
				check(restored.player.snapshot().pingPong,"Ping-pong setting lost");
				player.togglePingPong();
			}
			Capture probe;
			auto file=dir/"test.sctake";
			probe.start(recorder,getInput(Recorder::IMAGE),file,{30000,1001},dir);
			std::vector<MediaPlayer::State> expected;
			int n=0;
			for(float pos:{.23f,.84f,.72f,.06f,.06f,.41f}) {
				player.setPlayhead(pos,true,1.f,0.f);
				expected.push_back(waitFor([&](auto& s){return !s.video || std::abs(s.playhead-(1.-pos))<1e-5;}));
				int end=int(expected.size()*probe.rate*1001/30000);
				while(n<end) {
					probe.push({float(probe.rate),1.f/probe.rate,n},.2f,-.2f);
					++n;
				}
			}
			probe.stop();
			probe.join();
			check(probe.state==Capture::State::Saved,"Save failed");
			if(initial.video) check(expected[0].blend>0.f,"Expected frame blend");
			RecordingFormat fmt;
			fmt.size={160,90};
			fmt.workDirectory=dir.u8string();
			std::vector<std::vector<uint16_t>> pixels;
			for(int pass=0;pass<2;pass++) {
				Export job(file,dir/(pass?"second.mkv":"first.mkv"),fmt);
				check(job.frames==expected.size(),"Wrong frame count");
				for(size_t i=0;i<expected.size();i++) {
					bool done=job.next();
					check(done==(i+1==expected.size()),"Wrong end");
					auto& actual=job.media.at(0)->panel.state;
					auto& ref=expected[i];
					check(actual.frame->bytes==ref.frame->bytes && actual.blend==ref.blend,"Source mismatch");
					if(ref.blend>0) check(actual.nextFrame->bytes==ref.nextFrame->bytes,"Blend mismatch");
					if(!pass) pixels.push_back(job.pixels);
					else check(pixels[i]==job.pixels,"Render mismatch");
				}
			}
			if(initial.video) check(pixels[0]!=pixels[1] && pixels[3]==pixels[4],"Unexpected motion");
			// Exercise preflight errors without modifying the original file.
			auto* data=json_object_get(json_array_get(probe.graph->nodes,0),"data");
			auto* panel=dynamic_cast<MediaPanel*>(probe.graph->ids.begin()->first);
			auto rejects=[&](const char* reason) {
				try { MediaReplay unexpected(*panel,data); }
				catch(const std::runtime_error& e) { return std::string(e.what()).find(reason)==0; }
				return false;
			};
			json_object_set_new(data,"takeSource",json_string("modified"));
			check(rejects("Media changed"),"Changed file accepted");
			json_object_set_new(data,"path",json_string((dir/"missing.mp4").u8string().c_str()));
			check(rejects("Missing media"),"Missing file accepted");
			result<<"PASS";
		} catch(const std::exception& e) { result<<"FAIL "<<e.what(); }
		result.close();
		APP->window->close();
	}
}
