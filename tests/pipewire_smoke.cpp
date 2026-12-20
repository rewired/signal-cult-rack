#include <GL/glew.h>
#include <GLFW/glfw3.h>
#include "../src/video_sharing.hpp"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <unistd.h>

using namespace video::sharing;

int main(int argc,char** argv) {
	if (argc < 3 || !glfwInit()) return 1;
	bool send = !strcmp(argv[1],"send");
	const char* name = argv[2];
	glfwWindowHint(GLFW_VISIBLE,GLFW_FALSE);
	if (getenv("SC_TEST_EGL")) glfwWindowHint(GLFW_CONTEXT_CREATION_API,GLFW_EGL_CONTEXT_API);
	auto* win = glfwCreateWindow(64,64,"PipeWire Test",nullptr,nullptr);
	if (!win) return 2;
	glfwMakeContextCurrent(win);
	glewExperimental = GL_TRUE;
	if (glewInit() != GLEW_OK && !glGenFramebuffers) return 3;
	glGetError();
	fprintf(stderr,"%s: %s\n",argv[1],glGetString(GL_RENDERER));
	GLuint id;
	glGenTextures(1,&id);
	glBindTexture(GL_TEXTURE_2D,id);
	glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
	glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
	auto sender = send ? makeSender(name) : nullptr;
	auto receiver = send ? nullptr : makeReceiver(name);
	int width = 0, height = 0;
	auto allocate = [&](int w,int h) {
		if (width != w || height != h) {
			width=w; height=h;
			glBindTexture(GL_TEXTURE_2D,id);
			glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA16F,w,h,0,GL_RGBA,GL_UNSIGNED_BYTE,nullptr);
		}
		return id;
	};
	std::string mode;
	for (int stage=0; stage<5; ++stage) {
		if (stage==4 && send) {
			sender.reset();
			for (int i=0; i<500 && access("disconnected",F_OK); ++i) usleep(10000);
			if (access("disconnected",F_OK)) return 11;
			sender = makeSender(name);
		}
		const int w = stage ? 257 : 128, h = 96;
		std::vector<unsigned char> data(w*h*4), result(data.size());
		for (int i=0;i<w*h;++i) {
			data[4*i] = i%w;
			data[4*i+1] = i/w;
			data[4*i+2] = 50*stage;
			data[4*i+3] = 255-i/w;
		}
		if (send) {
			allocate(w,h);
			glBindTexture(GL_TEXTURE_2D,id);
			glTexSubImage2D(GL_TEXTURE_2D,0,0,0,w,h,GL_RGBA,GL_UNSIGNED_BYTE,data.data());
		}
		std::string ack = "ack-"+std::to_string(stage);
		bool matched = false;
		for (int tick=0;tick<800 && !matched;++tick) {
			glfwPollEvents();
			usleep(10000);
			if (send) {
				if (!sender->publish({id,w,h},stage==2)) return 4;
				matched = access(ack.c_str(),F_OK)==0;
			}
			else {
				auto status = receiver->receive(allocate,stage==3);
				if (stage==4 && status==Result::Waiting && access("disconnected",F_OK)) {
					auto names = sources();
					if (std::find(names.begin(),names.end(),name)==names.end()) {
						FILE* f = fopen("disconnected","w");
						if (!f) return 12;
						fclose(f);
					}
				}
				if (status==Result::Ready && width==w && height==h && receiver->name()==name) {
					glBindTexture(GL_TEXTURE_2D,id);
					glGetTexImage(GL_TEXTURE_2D,0,GL_RGBA,GL_UNSIGNED_BYTE,result.data());
					if (tick%100==50) fprintf(stderr,"first pixel %u,%u,%u,%u expected %u,%u,%u,%u\n",
						result[0],result[1],result[2],result[3],data[0],data[1],data[2],data[3]);
					matched = true;
					for (int y=0;y<h;++y) {
						auto row = data.begin()+4*w*y;
						matched &= std::equal(row,row+4*w,result.begin()+4*w*((stage==2 || stage==3) ? h-1-y : y));
					}
				}
			}
			std::string now = send ? sender->mode() : receiver->mode();
			if (mode!=now) { mode=now; fprintf(stderr,"%s mode %s\n",argv[1],mode.c_str()); }
			if (glGetError()!=GL_NO_ERROR) return 5;
		}
		if (!matched) { fprintf(stderr,"Timeout at stage %d, dimensions %dx%d\n",stage,width,height); return 6; }
		if (getenv("SC_EXPECT") && mode!=getenv("SC_EXPECT")) return 7;
		if (!send) {
			auto names = sources();
			if (std::find(names.begin(),names.end(),name)==names.end()) return 8;
			FILE* f = fopen(ack.c_str(),"w");
			if (!f) return 9;
			fclose(f);
		}
		fprintf(stderr,"PASS %s stage %d (%s)\n",argv[1],stage,mode.c_str());
	}
	if (send) {
		FILE* done = fopen("sender-done","w");
		if (!done) return 10;
		fclose(done);
	}
	else for (int i=0; i<200 && access("sender-done",F_OK); ++i) usleep(10000);
	sender.reset();
	receiver.reset();
	glDeleteTextures(1,&id);
	glfwDestroyWindow(win);
	glfwTerminate();
}
