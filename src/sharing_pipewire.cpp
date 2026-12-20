#include "video_sharing.hpp"
#include "pipewire_gpu.hpp"
#include <GLFW/glfw3.h>
#include "resolution.hpp"
#include "gpu_transfer.hpp"
#include <pipewire/pipewire.h>
#include <spa/param/video/format-utils.h>
#if __has_include(<spa/param/buffers.h>)
#include <spa/param/buffers.h>
#endif
#include <sys/mman.h>
#include <algorithm>
#include <set>
#include <climits>

namespace video::sharing {
namespace linuxvideo {

// Rack may already have initialized libpipewire for audio. Leave that runtime
// loaded, and never call pw_deinit on another plugin's behalf.
#define PW_API(X) X(pw_init) X(pw_main_loop_new) X(pw_main_loop_destroy) X(pw_main_loop_get_loop) \
 X(pw_context_new) X(pw_context_destroy) X(pw_context_connect) X(pw_core_disconnect) \
 X(pw_proxy_destroy) X(pw_properties_new) X(pw_properties_set) X(pw_stream_new) X(pw_stream_add_listener) \
 X(pw_stream_destroy) X(pw_stream_connect) X(pw_stream_update_params) X(pw_stream_dequeue_buffer) \
 X(pw_stream_queue_buffer) X(pw_stream_trigger_process)
struct Runtime {
#define MEMBER(sym) decltype(&::sym) sym = nullptr;
	PW_API(MEMBER)
#undef MEMBER
	bool ready = false;
	Runtime() {
		void* lib = dlopen("libpipewire-0.3.so.0", RTLD_NOW | RTLD_LOCAL);
		if (!lib) return;
#define LOAD(sym) sym = reinterpret_cast<decltype(sym)>(dlsym(lib,#sym)); if (!sym) return;
		PW_API(LOAD)
#undef LOAD
		pw_init(nullptr,nullptr);
		ready = true;
	}
};
#undef PW_API
Runtime& api() { static Runtime runtime; return runtime; }

struct PixelState {
	GLint pack, unpack;
	PixelState() {
		glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING,&pack);
		glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING,&unpack);
		glPushClientAttrib(GL_CLIENT_PIXEL_STORE_BIT);
		glBindBuffer(GL_PIXEL_PACK_BUFFER,0);
		glBindBuffer(GL_PIXEL_UNPACK_BUFFER,0);
		for (GLenum key : {GL_PACK_ROW_LENGTH,GL_PACK_SKIP_ROWS,GL_PACK_SKIP_PIXELS,
			GL_UNPACK_ROW_LENGTH,GL_UNPACK_SKIP_ROWS,GL_UNPACK_SKIP_PIXELS}) glPixelStorei(key,0);
		glPixelStorei(GL_PACK_ALIGNMENT,1);
		glPixelStorei(GL_UNPACK_ALIGNMENT,1);
	}
	~PixelState() {
		glPopClientAttrib();
		glBindBuffer(GL_PIXEL_PACK_BUFFER,pack);
		glBindBuffer(GL_PIXEL_UNPACK_BUFFER,unpack);
	}
};

struct Node { std::string name, serial; };
struct Slot {
	int fd = -1;
	int pitch = 0;
	GLuint texture = 0;
	GLsync fence = nullptr;
	void* memory = nullptr;
	size_t length = 0;
	~Slot() {
		if (fence) glDeleteSync(fence);
		if (texture) glDeleteTextures(1,&texture);
		if (length) munmap(memory,length);
		if (fd >= 0) close(fd);
	}
};

struct Endpoint;
static thread_local std::set<Endpoint*> receivers;

// Non-RT PipeWire events run only in iterate(0) on Rack's UI thread.
// Each endpoint owns its loop, so another panel cannot invalidate a borrowed
// texture or dispatch a callback while this endpoint is being destroyed.
struct Endpoint {
	const bool output;
	const std::string requested;
	std::string actual;
	Runtime& pw = api();
	pw_main_loop* main = nullptr;
	pw_loop* loop = nullptr;
	pw_context* context = nullptr;
	pw_core* core = nullptr;
	pw_registry* registry = nullptr;
	pw_stream* stream = nullptr;
	spa_hook registryHook{}, streamHook{}, coreHook{};
	pw_registry_events registryEvents{};
	pw_stream_events events{};
	pw_core_events coreEvents{};
	std::map<uint32_t,Node> nodes;
	uint32_t selected = PW_ID_ANY;
	pw_stream_state state = PW_STREAM_STATE_UNCONNECTED;
	Dma dma;
	bool capable = false, usingDma = false, fallback = false, broken = false;
	bool configured = false, haveFrame = false;
	int width = 0, height = 0;
	GLuint fbos[2]{};
	std::map<pw_buffer*,Slot> slots;
	PixelRead reads[2];
	int head = 0, count = 0;
	std::vector<unsigned char> pixels;
	PerfClock::time_point retry{};
	Texture incoming{};
	bool flipped = false;
	const Allocate* allocate = nullptr;
	Result result = Result::Waiting;
	uint32_t sequence = 0;
#ifdef SC_PIPEWIRE_TEST
	bool sequenceLogged = false;
#endif

	Endpoint(bool send,const std::string& name) : output(send), requested(name) {
		capable = pw.ready && dma.init(output);
#ifdef SC_PIPEWIRE_TEST
		fprintf(stderr,"endpoint %d DMA capable=%d\n",output,capable);
#endif
		if (!output) receivers.insert(this);
		registryEvents.version = PW_VERSION_REGISTRY_EVENTS;
		registryEvents.global = [](void* data,uint32_t id,uint32_t,const char* type,uint32_t,const spa_dict* props) {
			if (!props || strcmp(type,PW_TYPE_INTERFACE_Node)) return;
			auto cls = spa_dict_lookup(props,PW_KEY_MEDIA_CLASS);
			auto name = spa_dict_lookup(props,PW_KEY_NODE_NAME);
			auto serial = spa_dict_lookup(props,"object.serial");
			if (!cls || strncmp(cls,"Video/Source",12) || !name) return;
			static_cast<Endpoint*>(data)->nodes[id] = {name, serial ? serial : name};
		};
		registryEvents.global_remove = [](void* data,uint32_t id) {
			static_cast<Endpoint*>(data)->nodes.erase(id);
		};
		coreEvents.version = PW_VERSION_CORE_EVENTS;
		coreEvents.error = [](void* data,uint32_t id,int,int res,const char*) {
			if (id == PW_ID_CORE || res == -EPIPE) static_cast<Endpoint*>(data)->broken = true;
		};
		events.version = PW_VERSION_STREAM_EVENTS;
		events.state_changed = [](void* data,pw_stream_state,pw_stream_state state,const char*) {
			static_cast<Endpoint*>(data)->state = state;
		};
		events.param_changed = [](void* data,uint32_t id,const spa_pod* param) {
			if (id == SPA_PARAM_Format) static_cast<Endpoint*>(data)->format(param);
		};
		events.add_buffer = [](void* data,pw_buffer* b) { static_cast<Endpoint*>(data)->add(b); };
		events.remove_buffer = [](void* data,pw_buffer* b) { static_cast<Endpoint*>(data)->slots.erase(b); };
		// Do not dispatch GL from PipeWire callbacks. Poll the queues once
		// per UI frame, even when notifications are coalesced.
		events.process = [](void*) {};
	}
	~Endpoint() {
		if (!output) receivers.erase(this);
		closeLoop();
		if (fbos[0]) glDeleteFramebuffers(2,fbos);
	}
	void stop() {
		if (stream) pw.pw_stream_destroy(stream);
		stream = nullptr;
		slots.clear();
		for (auto& r : reads) r.release();
		head = count = 0;
		selected = PW_ID_ANY;
		actual.clear();
		haveFrame = configured = usingDma = false;
		state = PW_STREAM_STATE_UNCONNECTED;
		result = Result::Waiting;
	}
	void closeLoop() {
		stop();
		if (registry) pw.pw_proxy_destroy(reinterpret_cast<pw_proxy*>(registry));
		if (core) pw.pw_core_disconnect(core);
		if (context) pw.pw_context_destroy(context);
		if (loop) pw_loop_leave(loop);
		if (main) pw.pw_main_loop_destroy(main);
		registry = nullptr; core = nullptr; context = nullptr; loop = nullptr; main = nullptr;
		nodes.clear();
		broken = false;
	}
	bool connectLoop() {
		if (!pw.ready || PerfClock::now() < retry) return false;
		if (core) return true;
		main = pw.pw_main_loop_new(nullptr);
		if (main) loop = pw.pw_main_loop_get_loop(main);
		if (loop) {
			pw_loop_enter(loop);
			context = pw.pw_context_new(loop,nullptr,0);
		}
		if (context) core = pw.pw_context_connect(context,nullptr,0);
		if (core) {
			pw_core_add_listener(core,&coreHook,&coreEvents,this);
			if (output) return true;
			registry = pw_core_get_registry(core,PW_VERSION_REGISTRY,0);
			if (registry) {
				pw_registry_add_listener(registry,&registryHook,&registryEvents,this);
				return true;
			}
		}
		closeLoop();
		retry = PerfClock::now()+std::chrono::seconds(2);
		return false;
	}

	void start() {
		const char* direction = output ? "Source" : "Capture";
		auto props = pw.pw_properties_new(PW_KEY_MEDIA_TYPE,"Video",PW_KEY_MEDIA_CATEGORY,direction,
			PW_KEY_MEDIA_ROLE,"Production",PW_KEY_MEDIA_CLASS,output ? "Video/Source" : "Stream/Input/Video",
			PW_KEY_NODE_NAME,output ? requested.c_str() : "SignalCult.Receive",
			PW_KEY_NODE_DESCRIPTION,output ? requested.c_str() : "Signal Cult Video Receive",
			"node.dont-reconnect","true",nullptr);
		if (!props) return;
		if (!output) {
			auto& n = nodes.at(selected);
			pw.pw_properties_set(props,"target.object",n.serial.c_str());
			pw.pw_properties_set(props,"node.target",n.name.c_str());
		}
		stream = pw.pw_stream_new(core,output ? requested.c_str() : "Signal Cult Receive",props);
		if (!stream) { broken = true; return; }
		pw.pw_stream_add_listener(stream,&streamHook,&events,this);
		uint8_t bytes[2048];
		spa_pod_builder builder = SPA_POD_BUILDER_INIT(bytes,sizeof(bytes));
		const spa_pod* formats[2];
		unsigned n = 0;
		spa_rectangle size{uint32_t(output ? width : 640),uint32_t(output ? height : 480)};
		spa_rectangle min{1,1},max{dimensionLimit,dimensionLimit};
		for (int gpu = capable ? 1 : 0; gpu >= 0; --gpu) {
			spa_pod_frame frame;
			spa_pod_builder_push_object(&builder,&frame,SPA_TYPE_OBJECT_Format,SPA_PARAM_EnumFormat);
			spa_pod_builder_add(&builder,SPA_FORMAT_mediaType,SPA_POD_Id(SPA_MEDIA_TYPE_video),
				SPA_FORMAT_mediaSubtype,SPA_POD_Id(SPA_MEDIA_SUBTYPE_raw),
				SPA_FORMAT_VIDEO_format,SPA_POD_Id(SPA_VIDEO_FORMAT_BGRA),0);
			if (output) spa_pod_builder_add(&builder,SPA_FORMAT_VIDEO_size,SPA_POD_Rectangle(&size),0);
			else spa_pod_builder_add(&builder,SPA_FORMAT_VIDEO_size,SPA_POD_CHOICE_RANGE_Rectangle(&size,&min,&max),0);
			if (gpu) {
				spa_pod_builder_prop(&builder,SPA_FORMAT_VIDEO_modifier,SPA_POD_PROP_FLAG_MANDATORY);
				spa_pod_builder_long(&builder,0);
			}
			formats[n++] = static_cast<spa_pod*>(spa_pod_builder_pop(&builder,&frame));
		}
		int flags = output ? PW_STREAM_FLAG_DRIVER : PW_STREAM_FLAG_AUTOCONNECT;
		flags |= output && capable ? PW_STREAM_FLAG_ALLOC_BUFFERS : PW_STREAM_FLAG_MAP_BUFFERS;
		if (pw.pw_stream_connect(stream,output ? PW_DIRECTION_OUTPUT : PW_DIRECTION_INPUT,
			PW_ID_ANY,static_cast<pw_stream_flags>(flags),formats,n) < 0) broken = true;
	}
	void format(const spa_pod* param) {
		configured = haveFrame = false;
		if (!param) return;
		spa_video_info_raw info{};
		if (spa_format_video_raw_parse(param,&info) < 0 || info.format != SPA_VIDEO_FORMAT_BGRA ||
			!info.size.width || !info.size.height || info.size.width > dimensionLimit || info.size.height > dimensionLimit) {
			result = Result::UnsupportedSize;
			return;
		}
		width = info.size.width;
		height = info.size.height;
		usingDma = spa_pod_find_prop(param,nullptr,SPA_FORMAT_VIDEO_modifier) != nullptr;
		if (usingDma && (!capable || info.modifier != 0)) { fallback = true; return; }
		uint8_t bytes[1024];
		spa_pod_builder builder = SPA_POD_BUILDER_INIT(bytes,sizeof(bytes));
		int types = usingDma ? 1 << SPA_DATA_DmaBuf : 1 << SPA_DATA_MemFd;
		const spa_pod* params[] = { static_cast<spa_pod*>(spa_pod_builder_add_object(&builder,
			SPA_TYPE_OBJECT_ParamBuffers,SPA_PARAM_Buffers,
			SPA_PARAM_BUFFERS_buffers,SPA_POD_CHOICE_RANGE_Int(4,2,16),
			SPA_PARAM_BUFFERS_blocks,SPA_POD_Int(1),
			SPA_PARAM_BUFFERS_size,SPA_POD_Int(width*height*4),
			SPA_PARAM_BUFFERS_stride,SPA_POD_Int(width*4),
			SPA_PARAM_BUFFERS_dataType,SPA_POD_CHOICE_FLAGS_Int(types))) };
		configured = pw.pw_stream_update_params(stream,params,1) >= 0;
		if (!configured) fallback = true;
	}

	void add(pw_buffer* b) {
		auto& slot = slots[b];
		if (!output || !capable) return;
		auto& d = b->buffer->datas[0];
		const int type = usingDma ? SPA_DATA_DmaBuf : SPA_DATA_MemFd;
		if (!(d.type & (1u<<type))) { fallback = true; return; }
		slot.pitch = width*4;
		if (usingDma) slot.fd = dma.make(width,height,slot.pitch);
		else slot.fd = memfd_create("SignalCultVideo",MFD_CLOEXEC | MFD_ALLOW_SEALING);
		if (slot.fd < 0 || slot.pitch < width*4 || slot.pitch > INT_MAX/height) { fallback = true; return; }
		d.fd = slot.fd;
		d.type = type;
		d.flags = SPA_DATA_FLAG_READWRITE;
		d.mapoffset = 0;
		d.maxsize = slot.pitch*height;
		d.data = nullptr;
		if (!usingDma) {
			if (ftruncate(slot.fd,d.maxsize) || fcntl(slot.fd,F_ADD_SEALS,F_SEAL_SHRINK|F_SEAL_GROW|F_SEAL_SEAL)) {
				fallback = true;
				return;
			}
			slot.memory = mmap(nullptr,d.maxsize,PROT_READ|PROT_WRITE,MAP_SHARED,slot.fd,0);
			if (slot.memory == MAP_FAILED) { fallback = true; return; }
			slot.length = d.maxsize;
			d.data = slot.memory;
		}
	}
	bool attach(GLenum target,GLuint texture) {
		if (!fbos[0]) glGenFramebuffers(2,fbos);
		glBindFramebuffer(target,fbos[target == GL_DRAW_FRAMEBUFFER]);
		glFramebufferTexture2D(target,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,texture,0);
		return glCheckFramebufferStatus(target) == GL_FRAMEBUFFER_COMPLETE;
	}
	void detach(GLenum target) {
		glFramebufferTexture2D(target,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,0,0);
		glBindFramebuffer(target,0);
	}
	bool probe() {
		int pitch = 0;
		int fd = dma.make(width,height,pitch);
		if (fd < 0) return false;
		auto texture = dma.import(fd,0,pitch,width,height);
		close(fd);
		if (!texture) return false;
		bool ok = attach(GL_DRAW_FRAMEBUFFER,texture);
		detach(GL_DRAW_FRAMEBUFFER);
		glDeleteTextures(1,&texture);
		return ok;
	}
	bool blit(Slot& slot,spa_data& d) {
		if (!slot.texture) {
			uint64_t offset = uint64_t(d.mapoffset) + d.chunk->offset;
			if (offset > INT_MAX) return false;
			slot.texture = dma.import(d.fd,int(offset),d.chunk->stride,width,height);
			if (!slot.texture) return false;
		}
		auto dest = output ? slot.texture : (*allocate)(width,height);
		if (!dest) { result = Result::UnsupportedSize; return false; }
		bool ok = attach(GL_READ_FRAMEBUFFER,output ? incoming.id : slot.texture);
		bool writable = attach(GL_DRAW_FRAMEBUFFER,dest);
		if (ok && writable) {
			glDisable(GL_SCISSOR_TEST);
			// PipeWire rows start at the top. Rack's GL images start at the bottom.
			glBlitFramebuffer(0,0,width,height,0,flipped ? 0 : height,width,flipped ? height : 0,
				GL_COLOR_BUFFER_BIT,GL_NEAREST);
			slot.fence = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE,0);
			glFlush();
			if (!slot.fence) glFinish();
		}
		detach(GL_READ_FRAMEBUFFER);
		detach(GL_DRAW_FRAMEBUFFER);
		return ok && writable;
	}
	bool sendMemory(spa_data& d) {
		const size_t bytes = size_t(width)*height*4;
		if (!d.data || d.maxsize < bytes || !PixelRead::supported()) return false;
		bool ready = false;
		pixels.resize(bytes);
		if (count) {
			auto status = reads[head].collect(pixels.data(),bytes);
			if (status == PixelRead::Error) { broken = true; return false; }
			if (status == PixelRead::Ready) { head ^= 1; --count; ready = true; }
		}
		if (count < 2) {
			bool valid = attach(GL_READ_FRAMEBUFFER,incoming.id);
			if (valid && reads[(head+count)%2].submit(bytes,[&]() {
				glReadPixels(0,0,width,height,GL_BGRA,GL_UNSIGNED_BYTE,nullptr);
			})) ++count;
			detach(GL_READ_FRAMEBUFFER);
		}
		if (!ready) return false;
		for (int y=0;y<height;++y)
			memcpy(static_cast<char*>(d.data)+y*width*4,pixels.data()+(flipped ? y : height-1-y)*width*4,width*4);
		return true;
	}
	bool receiveMemory(const spa_data& d) {
		auto& c = *d.chunk;
		if (!d.data || !c.size || c.offset > d.maxsize || c.stride < width*4) return false;
		const size_t required = size_t(height-1)*c.stride+width*4;
		if (required > std::min(c.size,d.maxsize-c.offset)) return false;
		GLuint dest = (*allocate)(width,height);
		if (!dest) { result = Result::UnsupportedSize; return false; }
		pixels.resize(size_t(width)*height*4);
		for (int y=0;y<height;++y)
			memcpy(pixels.data()+(flipped ? y : height-1-y)*width*4,
				static_cast<const char*>(d.data)+c.offset+size_t(y)*c.stride,width*4);
		glBindTexture(GL_TEXTURE_2D,dest);
		glTexSubImage2D(GL_TEXTURE_2D,0,0,0,width,height,GL_BGRA,GL_UNSIGNED_BYTE,pixels.data());
		return true;
	}
	void process() {
		if (!configured || fallback || !stream || (!output && !allocate)) return;
		auto b = pw.pw_stream_dequeue_buffer(stream);
		if (!b) return;
		auto buf = b->buffer;
		if (buf->n_datas != 1 || !buf->datas[0].chunk || !slots.count(b)) {
			pw.pw_stream_queue_buffer(stream,b);
			fallback = true;
			return;
		}
		auto& slot = slots.at(b);
		auto& d = buf->datas[0];
		auto& c = *d.chunk;
		if (output) {
			c.offset = 0;
			c.stride = usingDma ? slot.pitch : width*4;
			c.size = c.stride*height;
			c.flags = 0;
		}
		bool ready = false;
		if (!output && (c.flags & SPA_CHUNK_FLAG_CORRUPTED)) {
			pw.pw_stream_queue_buffer(stream,b);
			return;
		}
		if (usingDma) {
			ready = d.type == SPA_DATA_DmaBuf && blit(slot,d);
			if (!ready) fallback = true;
		}
		else if (d.type == SPA_DATA_MemFd || d.type == SPA_DATA_MemPtr)
			ready = output ? sendMemory(d) : receiveMemory(d);
		if (output) {
			if (!ready) c.size = 0;
			auto h = static_cast<spa_meta_header*>(spa_buffer_find_meta_data(buf,SPA_META_Header,sizeof(spa_meta_header)));
			if (h) {
				h->flags = 0;
				h->seq = sequence++;
				h->pts = std::chrono::duration_cast<std::chrono::nanoseconds>(PerfClock::now().time_since_epoch()).count();
				h->dts_offset = 0;
			}
		}
		else if (ready) haveFrame = true;
#ifdef SC_PIPEWIRE_TEST
		if (ready && !sequenceLogged) {
			fprintf(stderr,"PipeWire %s type=%u size=%u stride=%d mapped=%d\n",
				output ? "send" : "receive",d.type,c.size,c.stride,!!d.data);
			sequenceLogged = true;
		}
#endif
		if (!slot.fence) pw.pw_stream_queue_buffer(stream,b);
	}
	void recycle() {
		for (auto& pair : slots) {
			auto& slot = pair.second;
			if (!slot.fence) continue;
			auto status = glClientWaitSync(slot.fence,0,0);
			if (status == GL_TIMEOUT_EXPIRED) continue;
			if (status == GL_WAIT_FAILED) { glFinish(); fallback = true; }
			glDeleteSync(slot.fence);
			slot.fence = nullptr;
			pw.pw_stream_queue_buffer(stream,pair.first);
		}
	}
	void step(bool flip) {
		if (!connectLoop()) return;
		PixelState guard;
		flipped = flip;
		result = Result::Waiting;
		recycle();
		for (int i=0;i<4 && !broken;++i) {
			int n = pw_loop_iterate(loop,0);
			if (n < 0 && n != -EINTR) broken = true;
			if (n <= 0) break;
		}
		if (broken) {
			closeLoop();
			retry = PerfClock::now()+std::chrono::seconds(1);
			return;
		}
		if (fallback || state == PW_STREAM_STATE_ERROR) {
			capable = fallback = false;
			stop();
			retry = PerfClock::now()+std::chrono::milliseconds(500);
			return;
		}
		if (output) {
			if (!stream) {
				if (capable) {
					capable = probe();
#ifdef SC_PIPEWIRE_TEST
					fprintf(stderr,"DMA renderable=%d\n",capable);
#endif
				}
				actual = requested;
				start();
			}
			if (state == PW_STREAM_STATE_STREAMING) {
				process();
				int rc = pw.pw_stream_trigger_process(stream);
				if (rc < 0 && rc != -EAGAIN) broken = true;
			}
		}
		else {
			if (stream && (!nodes.count(selected) || state == PW_STREAM_STATE_UNCONNECTED)) stop();
			if (!stream) for (const auto& pair : nodes) {
				if (!requested.empty() && requested != pair.second.name) continue;
				selected = pair.first;
				actual = pair.second.name;
				start();
				break;
			}
			if (state == PW_STREAM_STATE_STREAMING) process();
			if (haveFrame && result == Result::Waiting) result = Result::Ready;
		}
	}
	const char* transport() const {
		if (!pw.ready) return "No PipeWire";
		if (!core) return "Offline";
		if (!configured) return "Waiting";
		return usingDma ? "DMA-BUF" : "SHM";
	}
};

struct Output final : Sender, Endpoint {
	explicit Output(const std::string& n) : Endpoint(true,n) {}
	std::string name() const override { return actual; }
	const char* mode() const override { return transport(); }
	bool publish(Texture t,bool flip) override {
		if (!t.id || t.width < 1 || t.height < 1 || t.width > dimensionLimit || t.height > dimensionLimit) return false;
		if (width != t.width || height != t.height) {
			stop();
			width = t.width;
			height = t.height;
		}
		incoming = t;
		step(flip);
		incoming = {};
		return true;
	}
};
struct Input final : Receiver, Endpoint {
	explicit Input(const std::string& n) : Endpoint(false,n) {}
	std::string name() const override { return actual; }
	const char* mode() const override { return transport(); }
	Result receive(const Allocate& target,bool flip) override {
		allocate = &target;
		step(flip);
		allocate = nullptr;
		return result;
	}
};
} // namespace linuxvideo

const char* protocol() { return "PipeWire"; }
std::vector<std::string> sources() {
	std::set<std::string> names;
	for (auto* receiver : linuxvideo::receivers)
		for (auto& item : receiver->nodes) names.insert(item.second.name);
	return {names.begin(),names.end()};
}
std::unique_ptr<Sender> makeSender(const std::string& name) { return std::make_unique<linuxvideo::Output>(name); }
std::unique_ptr<Receiver> makeReceiver(const std::string& name) { return std::make_unique<linuxvideo::Input>(name); }
} // namespace video::sharing
