#pragma once
#include <EGL/egl.h>
#include <EGL/eglext.h>
#define GLEW_NO_GLU
#include <GL/glew.h>
#include <gbm.h>
#include <dlfcn.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <linux/memfd.h>
#if __has_include(<linux/udmabuf.h>)
#include <linux/udmabuf.h>
#endif
#include <cstring>
#include <cstdlib>

namespace video::sharing::linuxvideo {

// The Library sysroot uses glibc 2.23. Its Linux kernel ABI already
// provides memfd_create, but glibc only added the wrapper in 2.27.
inline int sharedFd(const char* name) {
	return int(syscall(SYS_memfd_create,name,MFD_CLOEXEC | MFD_ALLOW_SEALING));
}

inline bool sizeAndSeal(int fd, size_t bytes) {
#ifdef F_ADD_SEALS
	constexpr int addSeals = F_ADD_SEALS, seals = F_SEAL_SHRINK | F_SEAL_GROW | F_SEAL_SEAL;
#else
	// Linux UAPI values for older glibc fcntl.h headers.
	constexpr int addSeals = 1033, seals = 0x02 | 0x04 | 0x01;
#endif
	return ftruncate(fd,bytes) == 0 && fcntl(fd,addSeals,seals) == 0;
}

// Only negotiate DRM_FORMAT_ARGB8888, one plane, explicit linear modifier.
// EGL/GBM must remain optional for GLX, headless and software Rack hosts.
struct Dma {
	void* egl = nullptr;
	void* gbm = nullptr;
	EGLDisplay display = EGL_NO_DISPLAY;
	int deviceFd = -1;
	int udma = -1;
	gbm_device* device = nullptr;
	PFNEGLCREATEIMAGEKHRPROC create = nullptr;
	PFNEGLDESTROYIMAGEKHRPROC destroy = nullptr;
	using ImageTarget = void (*)(GLenum, void*);
	ImageTarget target = nullptr;
	decltype(&gbm_device_destroy) freeDevice = nullptr;
	decltype(&gbm_bo_create_with_modifiers) allocate = nullptr;
	decltype(&gbm_bo_get_fd) exportFd = nullptr;
	decltype(&gbm_bo_get_stride) stride = nullptr;
	decltype(&gbm_bo_get_modifier) modifier = nullptr;
	decltype(&gbm_bo_destroy) freeBo = nullptr;

	~Dma() {
		if (device) freeDevice(device);
		if (udma >= 0) close(udma);
		if (deviceFd >= 0) close(deviceFd);
		if (gbm) dlclose(gbm);
		if (egl) dlclose(egl);
	}

	bool init(bool output) {
		const char* forced = std::getenv("SC_PIPEWIRE_SHM");
		if ((forced && !strcmp(forced,"1")) || !GLEW_ARB_sync || !GLEW_ARB_framebuffer_object) return false;
		egl = dlopen("libEGL.so.1", RTLD_LOCAL | RTLD_NOW);
		if (!egl) return false;
		auto current = reinterpret_cast<decltype(&eglGetCurrentDisplay)>(dlsym(egl,"eglGetCurrentDisplay"));
		auto proc = reinterpret_cast<decltype(&eglGetProcAddress)>(dlsym(egl,"eglGetProcAddress"));
		if (!current || !proc || !(display = current())) return false;
		create = reinterpret_cast<PFNEGLCREATEIMAGEKHRPROC>(proc("eglCreateImageKHR"));
		destroy = reinterpret_cast<PFNEGLDESTROYIMAGEKHRPROC>(proc("eglDestroyImageKHR"));
		target = reinterpret_cast<ImageTarget>(proc("glEGLImageTargetTexture2DOES"));
		auto query = reinterpret_cast<PFNEGLQUERYDMABUFMODIFIERSEXTPROC>(proc("eglQueryDmaBufModifiersEXT"));
		if (!query || !create || !destroy || !target || !glewGetExtension("GL_OES_EGL_image")) return false;
		EGLuint64KHR mods[128]{};
		EGLBoolean external[128]{};
		EGLint count = 0;
		if (!query(display, GBM_FORMAT_ARGB8888, 128, mods, external, &count)) return false;
		bool linear = false;
		for (int i=0; i<count && i<128; ++i) if (!mods[i] && !external[i]) linear = true;
		if (!linear || !output) return linear;
		if (initDevice(proc)) return true;
#ifdef UDMABUF_CREATE
		return (udma = open("/dev/udmabuf",O_RDWR | O_CLOEXEC)) >= 0;
#else
		return false;
#endif
	}

	bool initDevice(decltype(&eglGetProcAddress) proc) {

		auto attr = reinterpret_cast<PFNEGLQUERYDISPLAYATTRIBEXTPROC>(proc("eglQueryDisplayAttribEXT"));
		auto queryDevice = reinterpret_cast<PFNEGLQUERYDEVICESTRINGEXTPROC>(proc("eglQueryDeviceStringEXT"));
		EGLAttrib dev = 0;
		if (!attr || !queryDevice || !attr(display, EGL_DEVICE_EXT, &dev)) return false;
		const char* path = queryDevice(reinterpret_cast<EGLDeviceEXT>(dev), EGL_DRM_RENDER_NODE_FILE_EXT);
		if (!path || (deviceFd = open(path, O_RDWR | O_CLOEXEC)) < 0) return false;
		gbm = dlopen("libgbm.so.1", RTLD_LOCAL | RTLD_NOW);
		if (!gbm) return false;
		auto openDevice = reinterpret_cast<decltype(&gbm_create_device)>(dlsym(gbm,"gbm_create_device"));
		freeDevice = reinterpret_cast<decltype(freeDevice)>(dlsym(gbm,"gbm_device_destroy"));
		allocate = reinterpret_cast<decltype(allocate)>(dlsym(gbm,"gbm_bo_create_with_modifiers"));
		freeBo = reinterpret_cast<decltype(freeBo)>(dlsym(gbm,"gbm_bo_destroy"));
		exportFd = reinterpret_cast<decltype(exportFd)>(dlsym(gbm,"gbm_bo_get_fd"));
		stride = reinterpret_cast<decltype(stride)>(dlsym(gbm,"gbm_bo_get_stride"));
		modifier = reinterpret_cast<decltype(modifier)>(dlsym(gbm,"gbm_bo_get_modifier"));
		return openDevice && freeDevice && allocate && freeBo && exportFd && stride && modifier
			&& (device = openDevice(deviceFd));
	}

	int make(int w, int h, int& pitch) {
#ifdef UDMABUF_CREATE
		// Mesa's software renderer can import linear kernel DMA-BUFs even
		// when there is no DRM render node. Never advertise plain memfd as DMA.
		if (udma >= 0) {
			pitch = (4*w+63)&~63;
			auto page = sysconf(_SC_PAGESIZE);
			if (page <= 0) return -1;
			size_t bytes = (size_t(pitch)*h+page-1)/page*page;
			int mem = sharedFd("SignalCultLinear");
			if (mem < 0) return -1;
			udmabuf_create args{unsigned(mem),UDMABUF_FLAGS_CLOEXEC,0,bytes};
			int fd = -1;
			if (sizeAndSeal(mem,bytes))
				fd = ioctl(udma,UDMABUF_CREATE,&args);
			close(mem);
			return fd;
		}
#endif
		uint64_t linear = 0;
		auto bo = allocate(device, w, h, GBM_FORMAT_ARGB8888, &linear, 1);
		if (!bo) return -1;
		pitch = stride(bo);
		int fd = modifier(bo) == 0 ? exportFd(bo) : -1;
		freeBo(bo);
		return fd;
	}

	GLuint import(int fd, int offset, int pitch, int width, int height) {
		if (fd < 0 || offset < 0 || pitch < 4*width) return 0;
		const EGLint attrs[] = { EGL_WIDTH,width, EGL_HEIGHT,height,
			EGL_LINUX_DRM_FOURCC_EXT, GBM_FORMAT_ARGB8888,
			EGL_DMA_BUF_PLANE0_FD_EXT,fd, EGL_DMA_BUF_PLANE0_OFFSET_EXT,offset,
			EGL_DMA_BUF_PLANE0_PITCH_EXT,pitch, EGL_DMA_BUF_PLANE0_MODIFIER_LO_EXT,0,
			EGL_DMA_BUF_PLANE0_MODIFIER_HI_EXT,0, EGL_NONE };
		auto image = create(display,EGL_NO_CONTEXT,EGL_LINUX_DMA_BUF_EXT,nullptr,attrs);
		if (!image) return 0;
		GLuint texture = 0;
		glGenTextures(1,&texture);
		glBindTexture(GL_TEXTURE_2D,texture);
		glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
		glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
		target(GL_TEXTURE_2D,image);
		destroy(display,image);
		return texture;
	}
};
} // namespace video::sharing::linuxvideo
