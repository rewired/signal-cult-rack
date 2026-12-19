// FFV1/PCM fixture, 48 kHz. Channel k carries 0.1 * sin(2*pi*100*k*t).
if (auto* channels = std::getenv("SC_AUDIO_QA")) {
	const int n = std::atoi(channels);
	Media test;
	test.audio.start(initial.path);
	test.duration = initial.seconds;
	test.nativeRate = 24.;
	test.audioPlay = true;
	test.audioLoop = true;
	for (int id : {Media::LEFT, Media::RIGHT, Media::POLY}) test.outputs[id].channels = 1;
	auto waitAudio = [&](double position) {
		ClipAudio::Sample value;
		for (int i=0; i<4000; ++i) {
			if (test.audio.read(position,value)) return;
			std::this_thread::sleep_for(std::chrono::milliseconds(4));
		}
		throw std::runtime_error("Audio timeout");
	};
	if (!n) {
		for(int i=0;i<4000 && test.audio.status==ClipAudio::Status::Loading;++i)
			std::this_thread::sleep_for(std::chrono::milliseconds(4));
		check(test.audio.status==ClipAudio::Status::Silent,"Missing audio track");
	} else {
		waitAudio(0.);
		check(test.audio.count()==n,"Channel count");
		double energyL=0.,energyR=0.;
		auto validate=[&](int i) {
			check(test.outputs[Media::POLY].getChannels()==n,"Polyphony");
			for(int c=0;c<n;c++) {
				float v=test.outputs[Media::POLY].getVoltage(c);
				double expected=.5*std::sin(2*M_PI*100*(c+1)*i/48000.);
				if (std::abs(v-expected)>=.001)
					throw std::runtime_error("Channel "+std::to_string(c)+" sample "+std::to_string(i)
						+" expected "+std::to_string(expected)+" got "+std::to_string(v));
			}
			float l=test.outputs[Media::LEFT].getVoltage(),r=test.outputs[Media::RIGHT].getVoltage();
			energyL+=l*l; energyR+=r*r;
			if(n<=2) check(l==test.outputs[Media::POLY].getVoltage(0) && r==test.outputs[Media::POLY].getVoltage(n-1),"Stereo mismatch");
		};
		for(int i=0;i<4800;i++) { test.process({48000.f,1.f/48000,i}); validate(i); }
		check(energyL>1 && energyR>1,"Silent stereo");
		test.audioPlay=false;
		test.process({48000.f,1.f/48000,4800});
		check(!test.outputs[Media::LEFT].getVoltage() && !test.outputs[Media::POLY].getVoltage(),"Pause");
		// Check the streaming page boundary, a distant seek and the loop seam.
		if(initial.seconds>8.) {
			waitAudio(2.);
			test.audioPlay=true;
			test.seekAudio((2.-64./48000.)/initial.seconds);
			for(int i=-64;i<64;i++) { test.process({48000.f,1.f/48000,5000+i}); validate(i); }
			waitAudio(initial.seconds-.1);
			test.seekAudio(1.-64./48000./initial.seconds);
			for(int i=-64;i<64;i++) { test.process({48000.f,1.f/48000,5300+i}); validate(i); }
			waitAudio(initial.seconds-.1);
		}
		// Both ends of a ping-pong cycle, at exact sample boundaries.
		test.audioPingPong = true;
		test.audioPlay = true;
		waitAudio(initial.seconds-1./48000.);
		test.seekAudio(1.-32./48000./initial.seconds);
		for(int i=-32;i<32;++i) {
			test.process({48000.f,1.f/48000,5500+i});
			validate(i<0 ? i : -1-i);
		}
		waitAudio(0.);
		test.seekAudio(2.-32./48000./initial.seconds);
		for(int i=-32;i<32;++i) {
			test.process({48000.f,1.f/48000,5600+i});
			validate(i<0 ? -1-i : i);
		}
		test.audioPingPong = false;
		test.params[Media::TRIM_IN].setValue(1.f);
		test.params[Media::TRIM_OUT].setValue(0.f);
		test.seekAudio(0.);
		test.audioPlay=true;
		waitAudio(initial.seconds-1./48000.);
		for(int i=0;i<480;i++) { test.process({48000.f,1.f/48000,5801+i}); validate(-1-i); }
		test.params[Media::TRIM_IN].setValue(0.f);
		test.params[Media::TRIM_OUT].setValue(1.f);
		waitAudio(0.);
		test.seekAudio(0.);
		for(int i=0;i<480;i++) { test.process({96000.f,1.f/96000,6400+i}); if(!(i%2)) validate(i/2); }
		test.inputs[Media::FPS_CV].channels=1;
		test.inputs[Media::FPS_CV].setVoltage(4.8f);
		for(int i=0;i<16;i++) test.process({48000.f,1.f/48000,7000+i});
		test.seekAudio(0.);
		for(int i=0;i<480;i++) { test.process({48000.f,1.f/48000,7100+i}); validate(2*i); }
	}
}
