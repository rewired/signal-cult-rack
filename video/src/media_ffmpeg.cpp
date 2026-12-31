#include "media_ffmpeg.hpp"
#include "clip_audio.hpp"
#include "video_encoder.hpp"

#ifdef _WIN32
#include <windows.h>
#else
#include "process_posix.hpp"
#endif
#include <jansson.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <charconv>
#include <cmath>
#include <cstring>
#include <cwchar>
#include <deque>
#include <locale>
#include <fstream>
#include <sstream>

namespace video {

#ifdef _WIN32
bool writableDirectory(const std::filesystem::path& path) {
	HANDLE dir = CreateFileW(path.c_str(), FILE_ADD_FILE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
		nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr);
	if (dir == INVALID_HANDLE_VALUE) return false;
	CloseHandle(dir);
	std::error_code ec;
	return std::filesystem::is_directory(path, ec);
}

namespace {

class Handle {
	HANDLE handle = nullptr;

public:
	Handle() = default;
	explicit Handle(HANDLE value) : handle(value) {}
	~Handle() { reset(); }
	Handle(const Handle&) = delete;
	Handle& operator=(const Handle&) = delete;

	explicit operator bool() const { return handle && handle != INVALID_HANDLE_VALUE; }
	HANDLE get() const { return handle; }
	HANDLE* out() { return &handle; }
	void reset(HANDLE value = nullptr) {
		if (*this)
			CloseHandle(handle);
		handle = value;
	}
};

struct Pipe {
	Handle read;
	Handle write;

	bool open() {
		SECURITY_ATTRIBUTES inheritable{sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE};
		return CreatePipe(read.out(), write.out(), &inheritable, 0)
			&& SetHandleInformation(read.get(), HANDLE_FLAG_INHERIT, 0);
	}

	bool openVideoStream(bool childReads = false) {
		static std::atomic<unsigned> serial{0};
		const std::wstring name = L"\\\\.\\pipe\\SignalCult-" + std::to_wstring(GetCurrentProcessId())
			+ L"-" + std::to_wstring(serial.fetch_add(1, std::memory_order_relaxed));
		constexpr DWORD bufferBytes = 1u << 20;
		auto& parent = childReads ? write : read;
		auto& child = childReads ? read : write;
		const DWORD direction = childReads ? PIPE_ACCESS_OUTBOUND : PIPE_ACCESS_INBOUND;
		parent.reset(CreateNamedPipeW(name.c_str(), direction | FILE_FLAG_OVERLAPPED | FILE_FLAG_FIRST_PIPE_INSTANCE,
			PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT | PIPE_REJECT_REMOTE_CLIENTS, 1,
			childReads ? bufferBytes : 0, childReads ? 0 : bufferBytes, 0, nullptr));
		if (!parent)
			return false;
		SECURITY_ATTRIBUTES inheritable{sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE};
		child.reset(CreateFileW(name.c_str(), childReads ? GENERIC_READ : GENERIC_WRITE, 0, &inheritable, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr));
		return !!child;
	}
};

std::wstring quote(const std::wstring& argument) {
	std::wstring quoted = L"\"";
	size_t slashes = 0;
	for (wchar_t ch : argument) {
		if (ch == L'\\') {
			++slashes;
			continue;
		}
		quoted.append(ch == L'"' ? 2 * slashes + 1 : slashes, L'\\');
		slashes = 0;
		quoted += ch;
	}
	quoted.append(2 * slashes, L'\\');
	return quoted + L'"';
}

std::filesystem::path findExecutable(const wchar_t* name) {
	const DWORD length = GetEnvironmentVariableW(L"PATH", nullptr, 0);
	std::wstring directories(length, L'\0');
	if (length == 0 || !GetEnvironmentVariableW(L"PATH", directories.data(), length))
		return {};
	directories.resize(wcslen(directories.c_str()));
	std::wistringstream paths(directories);
	std::wstring directory;
	while (std::getline(paths, directory, L';')) {
		if (directory.size() > 1 && directory.front() == L'"' && directory.back() == L'"')
			directory = directory.substr(1, directory.size() - 2);
		const std::filesystem::path candidate = std::filesystem::path(directory) / name;
		if (!candidate.is_absolute())
			continue;
		std::error_code error;
		if (std::filesystem::is_regular_file(candidate, error))
			return candidate;
	}
	return {};
}

class Process {
	Handle process;
	Handle job;
	Pipe stdoutPipe;
	Pipe stderrPipe;
	Pipe stdinPipe;
	Handle videoReadEvent;
	Handle videoWriteEvent;

public:
	~Process() { close(); }

	void close(bool waitForFiles = false) {
		// Let FFmpeg close the container before releasing the process tree.
		// The executable on PATH may itself be a launcher.
		if (waitForFiles && process && WaitForSingleObject(process.get(),0)==WAIT_TIMEOUT)
			finish(1500);
		job.reset();
		// Windows releases the child's file handles asynchronously on cancellation.
		if (waitForFiles && process)
			WaitForSingleObject(process.get(), 1500);
		process.reset();
		stdoutPipe.write.reset();
		stderrPipe.write.reset();
		stdoutPipe.read.reset();
		stderrPipe.read.reset();
		stdinPipe.read.reset();
		stdinPipe.write.reset();
		videoReadEvent.reset();
		videoWriteEvent.reset();
	}

	bool start(const std::filesystem::path& executable, const std::vector<std::wstring>& args,
		bool feedStdin = false, bool videoStdout = false) {
		close();
		if (!(videoStdout ? stdoutPipe.openVideoStream() : stdoutPipe.open()) || !stderrPipe.open()
			|| (feedStdin && !stdinPipe.openVideoStream(true)))
			return false;
		if (feedStdin) {
			videoWriteEvent.reset(CreateEventW(nullptr, TRUE, FALSE, nullptr));
			if (!videoWriteEvent)
				return false;
		}
		if (videoStdout) {
			videoReadEvent.reset(CreateEventW(nullptr, TRUE, FALSE, nullptr));
			if (!videoReadEvent)
				return false;
		}

		SECURITY_ATTRIBUTES inheritable{sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE};
		Handle stdinNull(CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &inheritable,
			OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr));
		job.reset(CreateJobObjectW(nullptr, nullptr));
		JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
		limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
		if (!stdinNull || !job || !SetInformationJobObject(job.get(), JobObjectExtendedLimitInformation, &limits, sizeof(limits)))
			return false;

		SIZE_T bytes = 0;
		InitializeProcThreadAttributeList(nullptr, 1, 0, &bytes);
		if (!bytes)
			return false;
		std::vector<unsigned char> storage(bytes);
		auto* attributes = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(storage.data());
		if (!InitializeProcThreadAttributeList(attributes, 1, 0, &bytes))
			return false;
		const auto deleteAttributes = [](LPPROC_THREAD_ATTRIBUTE_LIST list) { DeleteProcThreadAttributeList(list); };
		std::unique_ptr<_PROC_THREAD_ATTRIBUTE_LIST, decltype(deleteAttributes)> owner(attributes, deleteAttributes);
		HANDLE inherit[] = {feedStdin ? stdinPipe.read.get() : stdinNull.get(), stdoutPipe.write.get(), stderrPipe.write.get()};
		if (!UpdateProcThreadAttribute(attributes, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, inherit, sizeof(inherit), nullptr, nullptr))
			return false;
		STARTUPINFOEXW startup{};
		startup.StartupInfo.cb = sizeof(startup);
		startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
		startup.StartupInfo.hStdInput = inherit[0];
		startup.StartupInfo.hStdOutput = inherit[1];
		startup.StartupInfo.hStdError = inherit[2];
		startup.lpAttributeList = attributes;

		std::wstring command = quote(executable.native());
		for (const auto& arg : args)
			command += L" " + quote(arg);
		PROCESS_INFORMATION handles{};
		const DWORD flags = EXTENDED_STARTUPINFO_PRESENT | CREATE_NO_WINDOW | CREATE_SUSPENDED;
		const BOOL created = CreateProcessW(executable.c_str(), command.data(), nullptr, nullptr, TRUE, flags,
			nullptr, nullptr, &startup.StartupInfo, &handles);
		stdoutPipe.write.reset();
		stderrPipe.write.reset();
		stdinPipe.read.reset();
		if (!created)
			return false;
		process.reset(handles.hProcess);
		Handle thread(handles.hThread);
		if (!AssignProcessToJobObject(job.get(), process.get()) || ResumeThread(thread.get()) == static_cast<DWORD>(-1)) {
			TerminateProcess(process.get(), 1);
			close();
			return false;
		}
		return true;
	}

	static int read(HANDLE pipe, void* output, DWORD capacity) {
		DWORD pending = 0;
		if (!PeekNamedPipe(pipe, nullptr, 0, nullptr, &pending, nullptr))
			return GetLastError() == ERROR_BROKEN_PIPE ? -1 : -2;
		if (!pending)
			return 0;
		DWORD count = 0;
		if (!ReadFile(pipe, output, std::min(pending, capacity), &count, nullptr))
			return GetLastError() == ERROR_BROKEN_PIPE ? -1 : -2;
		return static_cast<int>(count);
	}

	int readStdout(void* output, DWORD capacity) const { return read(stdoutPipe.read.get(), output, capacity); }
	int readStderr(void* output, DWORD capacity) const { return read(stderrPipe.read.get(), output, capacity); }
	void closeInput() { stdinPipe.write.reset(); }

	// Complete pending reads before releasing the caller's buffer, including on cancellation.
	template <typename Pump>
	int readVideo(void* output, DWORD capacity, Pump pump) const {
		const HANDLE pipe = stdoutPipe.read.get();
		OVERLAPPED operation{};
		operation.hEvent = videoReadEvent.get();
		ResetEvent(operation.hEvent);
		DWORD bytes = 0;
		if (ReadFile(pipe, output, capacity, &bytes, &operation))
			return bytes ? static_cast<int>(bytes) : -1;
		const DWORD started = GetLastError();
		if (started != ERROR_IO_PENDING)
			return started == ERROR_BROKEN_PIPE ? -1 : -2;
		for (;;) {
			const DWORD wait = WaitForSingleObject(operation.hEvent, 8);
			if (wait == WAIT_OBJECT_0) {
				if (GetOverlappedResult(pipe, &operation, &bytes, FALSE))
					return bytes ? static_cast<int>(bytes) : -1;
				return GetLastError() == ERROR_BROKEN_PIPE ? -1 : -2;
			}
			if (wait == WAIT_TIMEOUT && pump())
				continue;
			CancelIoEx(pipe, &operation);
			// A read may have completed just before cancellation.
			if(GetOverlappedResult(pipe, &operation, &bytes, TRUE) && bytes)
				return static_cast<int>(bytes);
			return wait == WAIT_TIMEOUT ? -3 : -2;
		}
	}

	bool write(const void* input, size_t bytes, const std::atomic<bool>* cancelled=nullptr, DWORD stallMs = 30000) {
		auto* data = static_cast<const unsigned char*>(input);
		const HANDLE pipe = stdinPipe.write.get();
		char diagnostics[4096];
		while (bytes) {
			DWORD written = 0;
			const DWORD chunk = static_cast<DWORD>(std::min(bytes, size_t{1 << 20}));
			OVERLAPPED op{};
			op.hEvent = videoWriteEvent.get();
			ResetEvent(op.hEvent);
			(void)readStderr(diagnostics, sizeof(diagnostics));
			if (!WriteFile(pipe, data, chunk, &written, &op)) {
				if (GetLastError() != ERROR_IO_PENDING)
					return false;
				const auto start = GetTickCount64();
				for (;;) {
					const DWORD wait = WaitForSingleObject(op.hEvent, 10);
					if (wait == WAIT_OBJECT_0) {
						if (!GetOverlappedResult(pipe, &op, &written, FALSE))
							return false;
						break;
					}
					if (wait != WAIT_TIMEOUT || (cancelled && cancelled->load()) || GetTickCount64() - start >= stallMs) {
						CancelIoEx(pipe, &op);
						// Keep the buffer and OVERLAPPED alive until cancellation completes.
						GetOverlappedResult(pipe, &op, &written, TRUE);
						return false;
					}
					(void)readStderr(diagnostics, sizeof(diagnostics));
				}
			}
			if (!written)
				return false;
			data += written;
			bytes -= written;
		}
		return true;
	}

	bool finish(ULONGLONG timeout = 30000,const std::atomic<bool>* cancelled=nullptr) {
		closeInput();
		const ULONGLONG deadline = GetTickCount64() + timeout;
		char buffer[4096];
		do {
			(void)readStderr(buffer, sizeof(buffer));
			if (WaitForSingleObject(process.get(), 10) == WAIT_OBJECT_0)
				return succeeded();
		} while ((!cancelled || !cancelled->load()) && GetTickCount64() < deadline);
		return false;
	}

	bool succeeded() const {
		if (WaitForSingleObject(process.get(), 1000) != WAIT_OBJECT_0)
			return false;
		DWORD exitCode = 1;
		return GetExitCodeProcess(process.get(), &exitCode) && exitCode == 0;
	}
};

std::wstring pathArgument(const std::filesystem::path& path) { return path.native(); }
#else
namespace {
using namespace posixMedia;
#endif

int integer(json_t* value) {
	if (json_is_integer(value)) {
		const json_int_t number = json_integer_value(value);
		if (number >= -1'000'000 && number <= 1'000'000)
			return static_cast<int>(number);
	}
	const char* text = json_string_value(value);
	int result = 0;
	if (text && std::from_chars(text, text + std::strlen(text), result).ec == std::errc{})
		return result;
	return 0;
}

int componentBits(json_t* stream) {
	const int declared = integer(json_object_get(stream, "bits_per_raw_sample"));
	if (declared > 0 && declared <= 16)
		return declared;
	const char* name = json_string_value(json_object_get(stream, "pix_fmt"));
	const std::string_view format = name ? name : "";
	for (int bits : {9, 10, 12, 14, 16}) {
		const auto suffix = std::to_string(bits);
		if (format.size() >= suffix.size() + 2 && format.substr(format.size() - suffix.size() - 2, suffix.size()) == suffix
			&& (format.substr(format.size() - 2) == "le" || format.substr(format.size() - 2) == "be"))
			return bits;
	}
	if (format == "rgb24" || format == "bgr24" || format == "rgba" || format == "bgra" || format == "nv12"
		|| format == "yuv420p" || format == "yuv422p" || format == "yuv444p")
		return 8;
	return 0;
}

bool opaquePixelFormat(std::string_view format) {
	const auto starts = [format](std::string_view prefix) { return format.substr(0, prefix.size()) == prefix; };
	return (starts("yuv") && !starts("yuva")) || starts("gbrp") || starts("gray")
		|| starts("nv") || starts("p0") || starts("p2") || starts("rgb24") || starts("bgr24")
		|| starts("rgb48") || starts("bgr48");
}

using Time = std::chrono::nanoseconds;

Time timeValue(std::string_view line, std::string_view key, Time fallback) {
	const size_t start = line.find(key);
	if (start == std::string_view::npos)
		return fallback;
	std::istringstream input(std::string(line.substr(start + key.size())));
	input.imbue(std::locale::classic());
	double time = 0.;
	if (!(input >> time) || !std::isfinite(time) || std::abs(time) > 31'536'000.)
		return fallback;
	return std::chrono::duration_cast<Time>(std::chrono::duration<double>(time));
}

} // namespace

void ClipAudio::stop() {
	cancel = true;
	if (worker.joinable()) worker.join();
	channels = 0;
	for (auto& page : pages) {
		while (page.busy.test_and_set(std::memory_order_acquire)) std::this_thread::yield();
		page.number = -1;
		std::vector<float>().swap(page.samples);
		page.busy.clear(std::memory_order_release);
	}
	status = Status::Idle;
}

void ClipAudio::start(const std::string& path) {
	stop();
	cancel = false;
	wanted = 0;
	loopPage = -1;
	status = Status::Loading;
	try {
		worker = std::thread([this, path] {
			try { run(path); }
			catch (...) { status = Status::Failed; }
		});
	} catch (...) { status = Status::Failed; }
}

void ClipAudio::run(std::string path) {
	const auto probeExe = findExecutable(L"ffprobe.exe");
	const auto ffmpeg = findExecutable(L"ffmpeg.exe");
	const auto file = std::filesystem::u8path(path);
	Process probe;
	if (ffmpeg.empty() || probeExe.empty() || !probe.start(probeExe, {
		L"-v", L"error", L"-protocol_whitelist", L"file,pipe", L"-select_streams", L"a:0",
		L"-show_entries", L"stream=channels", L"-of", L"json", L"-i", pathArgument(file)})) {
		status = Status::Failed;
		return;
	}
	char buf[4096];
	std::string report;
	while (!cancel && report.size() < 65536) {
		int bytes = probe.readStdout(buf, sizeof(buf));
		if (bytes < 0) break;
		report.append(buf, bytes);
		probe.readStderr(buf, sizeof(buf));
		if (!bytes) Sleep(2);
	}
	if (cancel) return;
	std::unique_ptr<json_t, decltype(&json_decref)> root(json_loadb(report.data(), report.size(), 0, nullptr), json_decref);
	if (!root || !probe.succeeded()) { status = Status::Failed; return; }
	auto* stream = json_array_get(json_object_get(root.get(), "streams"), 0);
	if (!stream) { status = Status::Silent; return; }
	const int n = integer(json_object_get(stream, "channels"));
	if (n < 1 || n > 8) { status = Status::Unsupported; return; }
	const int stride = n > 2 ? n + 2 : n;
	// Keep the source channels in decoder order. Downmix the other branch
	// with its original speaker layout and normalize the stereo matrix.
	std::wstring filter = L"[0:a:0]aresample=48000:async=1:first_pts=0";
	if (n > 2) {
		const auto layout = std::to_wstring(n) + L"c";
		filter += L",asplit=2[pcm][copy];[pcm]pan=" + layout;
		for (int c = 0; c < n; ++c) {
			auto name = L"c" + std::to_wstring(c);
			filter += L"|" + name + L"=" + name;
		}
		filter += L",aformat=sample_fmts=flt:channel_layouts=" + layout + L"[raw];"
			L"[copy]aresample=ochl=stereo:rematrix_maxval=1,aformat=sample_fmts=flt:channel_layouts=stereo[mix];"
			L"[raw][mix]amerge=inputs=2";
	}
	filter += L"[out]";
	channels = n;
	std::vector<float> scratch;
	Process pcm;
	int64_t next = -1;
	std::array<float, 10> overlap{};
	while (!cancel) {
		const int64_t current = wanted.load();
		// Pin the loop entry as well as both neighbors of the playhead.
		const std::array<int64_t,4> needed{current, current + 1, current - 1, loopPage.load()};
		int64_t number = -1;
		for (auto candidate : needed) {
			if (candidate >= 0 && std::none_of(pages.begin(), pages.end(), [candidate](const Page& p) {
				return p.number == candidate;
			})) {
				number = candidate;
				break;
			}
		}
		if (number < 0) { Sleep(4); continue; }
		auto slot = std::find_if(pages.begin(), pages.end(), [&](const Page& p) {
			auto tag = p.number.load();
			return tag < 0 || std::find(needed.begin(), needed.end(), tag) == needed.end();
		});
		if (slot == pages.end()) continue;
		scratch.assign((pageFrames + 1) * stride, 0.f);
		size_t filled = 0;
		if (number != next) {
			std::vector<std::wstring> args{L"-nostdin", L"-v", L"error", L"-protocol_whitelist", L"file,pipe"};
			if (number) args.insert(args.end(), {L"-ss", std::to_wstring(number * pageFrames / rate)});
			args.insert(args.end(), {L"-i", pathArgument(file), L"-filter_complex", filter, L"-map", L"[out]",
				L"-vn", L"-sn", L"-dn", L"-c:a", L"pcm_f32le", L"-f", L"f32le", L"pipe:1"});
			if (!pcm.start(ffmpeg, args, false, true)) { status = Status::Failed; return; }
		} else {
			std::copy_n(overlap.data(), stride, scratch.data());
			filled = stride * sizeof(float);
		}
		const size_t size = scratch.size() * sizeof(float);
		next = -1;
		while (!cancel && filled < size) {
			auto pump = [&] {
				pcm.readStderr(buf, sizeof(buf));
				return !cancel.load();
			};
			int bytes = pcm.readVideo(reinterpret_cast<char*>(scratch.data()) + filled, DWORD(size - filled), pump);
			if (cancel) return;
			if (bytes < 0) {
				if (bytes != -1 || !pcm.succeeded()) { status = Status::Failed; return; }
				break;
			}
			filled += bytes;
		}
		if (filled == size) {
			next = number + 1;
			std::copy_n(scratch.data() + pageFrames * stride, stride, overlap.data());
		}
		auto& page = *slot;
		while (page.busy.test_and_set(std::memory_order_acquire)) std::this_thread::yield();
		page.samples.swap(scratch);
		page.number = number;
		page.busy.clear(std::memory_order_release);
		status = Status::Ready;
	}
}

// Preview frames may be retained by two reverse blocks and by the UI.
// Reclaim on the last release, independent of which thread evicts the frame.
struct PreviewBuffers : std::enable_shared_from_this<PreviewBuffers> {
	std::mutex mutex;
	std::array<std::unique_ptr<MediaPixels>,128> free;
	size_t count=0,bytes=0;
	void recycle(MediaPixels* raw){
		std::unique_ptr<MediaPixels> frame(raw);
		std::lock_guard<std::mutex> lock(mutex);
		if(count==free.size() || bytes+frame->bytes.capacity()>(256u<<20))return;
		bytes+=frame->bytes.capacity();
		free[count++]=std::move(frame);
	}
	std::shared_ptr<MediaPixels> get(){
		std::unique_ptr<MediaPixels> frame;
		{
			std::lock_guard<std::mutex> lock(mutex);
			if(count){
				frame=std::move(free[--count]);
				bytes-=frame->bytes.capacity();
			}
		}
		if(frame)++decoderHits;
		else {++decoderMisses;frame=std::make_unique<MediaPixels>();}
		std::weak_ptr<PreviewBuffers> owner=shared_from_this();
		return {frame.release(),[owner](MediaPixels* p){
			if(auto pool=owner.lock())pool->recycle(p);
			else delete p;
		}};
	}
};

struct FfmpegDecoder::Implementation {
	std::shared_ptr<PreviewBuffers> recycled;
	// Decoder-thread ownership only. Published frames can outlive the decoder.
	std::shared_ptr<DecoderUpload> upload;
	std::array<std::shared_ptr<MediaPixels>,6> pool;
	std::shared_ptr<MediaPixels> acquire(){
		if(preview)return recycled->get();
		for(auto& slot:pool){
			if(!slot) slot=std::make_shared<MediaPixels>();
			if(slot.use_count()==1){++decoderHits;return slot;}
		}
		++decoderMisses;
		return std::make_shared<MediaPixels>();
	}
	struct Timing {
		Time pts;
		Time duration;
	};

	std::function<bool()> interrupted;
	std::filesystem::path ffmpeg;
	std::filesystem::path ffprobe;
	std::filesystem::path filename;
	Process clip;
	Size size, original;
	int bits = 0;
	bool vp9Alpha=false, allow420=false, preview=false, hardware=false, preparing=false;
	int threads=0;
	size_t produced=0;
	MediaPixels::Format pixelsFormat = MediaPixels::RGBA16;
	std::wstring rawFormat = L"rgba64le";
	Time frameDuration = std::chrono::milliseconds(33);
	Time clipDuration{};
	Time seekOrigin{};
	std::string partialLine;
	std::deque<Timing> timing;
	Time nextTimestamp{};

	explicit Implementation(std::function<bool()> cancelled) : interrupted(std::move(cancelled)),
		ffmpeg(findExecutable(L"ffmpeg.exe")), ffprobe(findExecutable(L"ffprobe.exe")) {}

	bool cancelled() const { return interrupted && interrupted(); }

	bool readMetadata(std::string& error) {
		Process probe;
		// Uppercase V excludes attached album artwork and thumbnails.
		if (!probe.start(ffprobe, {L"-v", L"error", L"-protocol_whitelist", L"file,pipe", L"-select_streams", L"V:0",
			L"-show_entries", L"stream=codec_name,width,height,pix_fmt,color_space,color_range,color_transfer,color_primaries,chroma_location,bits_per_raw_sample,avg_frame_rate,duration:stream_tags=alpha_mode:stream_side_data=rotation:format=duration",
			L"-of", L"json", L"-i", pathArgument(filename)})) {
			error = "Could not start ffprobe";
			return false;
		}
		std::string report;
		char buffer[4096];
		while (!cancelled()) {
			const int written = probe.readStdout(buffer, sizeof(buffer));
			if (written < 0)
				break;
			if (written > 0)
				report.append(buffer, written);
			if (report.size() > 65536)
				break;
			(void)probe.readStderr(buffer, sizeof(buffer));
			if (!written)
				Sleep(2);
		}
		std::unique_ptr<json_t, decltype(&json_decref)> metadata(json_loadb(report.data(), report.size(), 0, nullptr), json_decref);
		if (cancelled())
			return false;
		json_t* stream = metadata ? json_array_get(json_object_get(metadata.get(), "streams"), 0) : nullptr;
		if (!stream || !probe.succeeded()) {
			error = "FFmpeg could not inspect the video stream";
			return false;
		}
		const auto readDuration = [](json_t* object) {
			const char* value = json_string_value(json_object_get(object, "duration"));
			return value ? timeValue(value, "", Time{}) : Time{};
		};
		clipDuration = readDuration(stream);
		if (clipDuration.count() <= 0)
			clipDuration = readDuration(json_object_get(metadata.get(), "format"));
		size = {integer(json_object_get(stream, "width")), integer(json_object_get(stream, "height"))};
		if (size.width < 1 || size.height < 1 || size.width > dimensionLimit || size.height > dimensionLimit) {
			error = "Video dimensions must be 1–4096 px";
			return false;
		}
		int rotation = 0;
		if (json_t* sideData = json_object_get(stream, "side_data_list"); json_is_array(sideData)) {
			size_t idx = 0;
			json_t* item = nullptr;
			json_array_foreach(sideData, idx, item) {
				if (json_t* rot = json_object_get(item, "rotation")) {
					rotation = integer(rot);
					if (rotation != 0)
						break;
				}
			}
		}
		if (rotation % 180 == 90 || rotation % 180 == -90)
			std::swap(size.width, size.height);
		bits = componentBits(stream);
		const char* pixelFormat = json_string_value(json_object_get(stream, "pix_fmt"));
		// ffprobe often reports yuv420p even if WebM carries a second alpha bitstream.
		const char* codec=json_string_value(json_object_get(stream,"codec_name"));
		json_t* tags=json_object_get(stream,"tags");
		auto* alphaMode=json_object_get(tags,"ALPHA_MODE");
		if(!alphaMode)alphaMode=json_object_get(tags,"alpha_mode");
		const char* alpha=json_string_value(alphaMode);
		vp9Alpha=codec&&std::string(codec)=="vp9"&&alpha&&std::string(alpha)=="1";
		const bool rgbOnly = !vp9Alpha && pixelFormat && opaquePixelFormat(pixelFormat);
		const bool eightBit = bits > 0 && bits <= 8;
		// Preserve three channels for opaque sources, including scrub previews.
		if (rgbOnly) {
			pixelsFormat = eightBit ? MediaPixels::RGB8 : MediaPixels::RGB16;
			rawFormat = eightBit ? L"rgb24" : L"rgb48le";
		}
		else {
			pixelsFormat = eightBit ? MediaPixels::RGBA8 : MediaPixels::RGBA16;
			rawFormat = eightBit ? L"rgba" : L"rgba64le";
		}
		// Do not guess coefficients or discard alpha. Limit the native path
		// to tagged limited-range BT.709 with left-sited chroma.
		auto matches=[&](const char* key,const char* value){
			auto* tag=json_string_value(json_object_get(stream,key));
			return tag && !std::strcmp(tag,value);
		};
		const bool sdr=!matches("color_transfer","smpte2084") && !matches("color_transfer","arib-std-b67")
			&& !matches("color_primaries","bt2020");
		if(allow420 && sdr && !vp9Alpha && rotation==0 && size.width%2==0 && size.height%2==0
				&& matches("color_space","bt709") && matches("color_range","tv")
				&& matches("chroma_location","left")
				&& (matches("pix_fmt","yuv420p") || matches("pix_fmt","yuv420p10le"))){
			bool ten=matches("pix_fmt","yuv420p10le");
			pixelsFormat=ten?MediaPixels::YUV420_10:MediaPixels::YUV420;
			rawFormat=ten?L"yuv420p10le":L"yuv420p";
#ifdef _WIN32
			hardware=ten && !preview && upload && upload->hardware && matches("codec_name","hevc");
#endif
		}
		frameDuration = std::chrono::milliseconds(33);
		if (const char* rate = json_string_value(json_object_get(stream, "avg_frame_rate"))) {
			std::istringstream input(rate);
			input.imbue(std::locale::classic());
			int numerator = 0;
			int denominator = 0;
			char slash = 0;
			if ((input >> numerator >> slash >> denominator) && slash == '/' && numerator > 0 && denominator > 0)
				frameDuration = std::chrono::duration_cast<Time>(std::chrono::duration<double>(static_cast<double>(denominator) / numerator));
		}
		return true;
	}

	bool startClip(std::string& error, Time position = {}) {
		partialLine.clear();
		timing.clear();
		seekOrigin = position;
		nextTimestamp = position;
		const bool planar=pixelsFormat==MediaPixels::YUV420 || pixelsFormat==MediaPixels::YUV420_10;
		produced=0;
		std::wstring filter=L"showinfo=checksum=0,";
		if(!planar || size!=original){
			filter+=L"scale="+std::to_wstring(size.width)+L":"+std::to_wstring(size.height)+L":threads=4";
			if(planar)filter+=L":in_range=tv:out_range=tv:in_h_chr_pos=0:out_h_chr_pos=0";
			filter+=L",";
		}
		if(!planar)filter+=L"vflip,";
		filter+=L"format=";
		filter+=hardware?L"p010le":rawFormat;
		std::vector<std::wstring> args{L"-nostdin", L"-hide_banner", L"-loglevel", L"info", L"-nostats",
			L"-protocol_whitelist", L"file,pipe"};
		if(hardware)args.insert(args.end(),{L"-hwaccel",L"d3d11va"});
		else if(threads==4 || threads==6)args.insert(args.end(),{L"-threads:v",std::to_wstring(threads)});
		if (position.count() > 0) {
			args.push_back(L"-ss");
			args.push_back(std::to_wstring(std::chrono::duration_cast<std::chrono::microseconds>(position).count()) + L"us");
		}
		if(vp9Alpha)args.insert(args.end(),{L"-c:v",L"libvpx-vp9"});
		args.insert(args.end(), {L"-i", pathArgument(filename), L"-map", L"0:V:0", L"-an", L"-sn", L"-dn",
			L"-vf", filter, L"-fps_mode", L"passthrough", L"-c:v", L"rawvideo", L"-threads", L"1", L"-f", L"rawvideo", L"pipe:1"});
		if (!clip.start(ffmpeg, args, false, true)) {
			error = "Could not start FFmpeg video decoding";
			return false;
		}
		return true;
	}

	void drainTiming() {
		char buffer[4096];
		for (int reads = 0; reads < 16; ++reads) {
			const int count = clip.readStderr(buffer, sizeof(buffer));
			if (count < 1)
				break;
			partialLine.append(buffer, count);
			size_t start = 0;
			for (size_t end = partialLine.find('\n'); end != std::string::npos; end = partialLine.find('\n', start)) {
				const std::string_view line(partialLine.data() + start, end - start);
				if (line.find("Parsed_showinfo") != std::string_view::npos && line.find(" pts_time:") != std::string_view::npos) {
					const Time pts = seekOrigin + timeValue(line, " pts_time:", nextTimestamp - seekOrigin);
					const Time duration = timeValue(line, " duration_time:", frameDuration);
					timing.push_back({pts, duration});
					nextTimestamp = pts + duration;
				}
				start = end + 1;
			}
			partialLine.erase(0, start);
			if (partialLine.size() > 65536)
				partialLine.clear();
		}
	}
};

FfmpegDecoder::FfmpegDecoder(std::function<bool()> interrupted,std::shared_ptr<DecoderUpload> upload)
	: impl(std::make_unique<Implementation>(std::move(interrupted))) { impl->upload=std::move(upload); }
FfmpegDecoder::~FfmpegDecoder() = default;

// Clone immutable source metadata only. Pipe, events and timing queues
// belong to the new stream. No second probe at the loop boundary.
void FfmpegDecoder::copySource(const FfmpegDecoder& other){
	impl->preparing=true;
	impl->upload=other.impl->upload;
	impl->interrupted=other.impl->interrupted;
	impl->ffmpeg=other.impl->ffmpeg;
	impl->ffprobe=other.impl->ffprobe;
	impl->filename=other.impl->filename;
	impl->size=other.impl->size;
	impl->original=other.impl->original;
	impl->bits=other.impl->bits;
	impl->vp9Alpha=other.impl->vp9Alpha;
	impl->allow420=other.impl->allow420;
	impl->preview=other.impl->preview;
	impl->recycled=other.impl->recycled;
	impl->hardware=other.impl->hardware;
	impl->threads=other.impl->threads;
	impl->pixelsFormat=other.impl->pixelsFormat;
	impl->rawFormat=other.impl->rawFormat;
	impl->frameDuration=other.impl->frameDuration;
	impl->clipDuration=other.impl->clipDuration;
}

void FfmpegDecoder::activate(){ impl->preparing=false; }

bool FfmpegDecoder::available() const { return !impl->ffprobe.empty() && !impl->ffmpeg.empty(); }
void FfmpegDecoder::close() { impl->clip.close(); }

bool FfmpegDecoder::open(const std::filesystem::path& filename, std::string& error, bool preview, bool native420) {
	impl->clip.close();
	impl->allow420=native420;
	impl->preview=preview;
	impl->recycled=preview?std::make_shared<PreviewBuffers>():nullptr;
	impl->hardware=false;
	impl->threads=impl->upload?impl->upload->threads.load():0;
	impl->filename = filename;
	if (!impl->readMetadata(error)) return false;
	impl->original = impl->size;
	// Scale before the raw pipe. Keep showinfo upstream so take addresses
	// still select the same frames when replay opens the full-size source.
	if (preview && impl->size.megapixels() > 2.0736) {
		const double ratio = std::sqrt(0.9216 / impl->size.megapixels());
		impl->size = {std::max(1, int(std::round(impl->size.width * ratio))),
			std::max(1, int(std::round(impl->size.height * ratio)))};
	}
	if(impl->pixelsFormat==MediaPixels::YUV420 || impl->pixelsFormat==MediaPixels::YUV420_10){
		impl->size.width=std::max(2,impl->size.width & ~1);
		impl->size.height=std::max(2,impl->size.height & ~1);
	}
	return impl->startClip(error);
}

ClipFrame FfmpegDecoder::next(std::string& error) {
	error.clear();
	MediaPixels layout;
	layout.size=impl->size;
	layout.format=impl->hardware?MediaPixels::P010:impl->pixelsFormat;
	const auto length=layout.byteCount();
	auto& upload=impl->upload;
	std::unique_lock<std::mutex> lease;
	std::shared_ptr<MediaPixels> pixels;
	if(upload && !impl->preparing && !impl->preview && !layout.planar()){
		lease=std::unique_lock<std::mutex>(upload->gate);
		if(upload->capacity==length && !upload->closing)
			for(auto& slot:upload->slots)
				if(slot.use_count()==1){pixels=slot;break;}
		if(!pixels)lease.unlock();
	}
	if(!pixels)pixels=impl->acquire();
	pixels->size = impl->size;
	pixels->original = impl->original;
	pixels->format = layout.format;
	pixels->sourceBits = impl->bits;
	if(!pixels->mapped)pixels->bytes.resize(length);
	auto* destination=pixels->mapped?pixels->mapped:pixels->bytes.data();
	const auto readStart=std::chrono::steady_clock::now();
	size_t offset = 0;
	while (offset < length) {
		if (impl->cancelled())
			return {};
		impl->drainTiming();
		const int count = impl->clip.readVideo(destination + offset, length - offset, [&] {
			impl->drainTiming();
			return !impl->cancelled() && !(pixels->mapped && upload->closing);
		});
		// On context loss finish this frame in host memory, preserving
		// the bytes already consumed and the FFmpeg frame boundary.
		if(pixels->mapped && upload->closing && !impl->cancelled() && (count>=0 || count==-3)){
			if(count>0)offset+=count;
			auto host=impl->acquire();
			host->size=pixels->size;
			host->original=pixels->original;
			host->format=pixels->format;
			host->sourceBits=pixels->sourceBits;
			host->bytes.resize(length);
			std::memcpy(host->bytes.data(),destination,offset);
			pixels=std::move(host);
			destination=pixels->bytes.data();
			lease.unlock();
			continue;
		}
		if (count == -3)
			return {};
		if (count < 0) {
			if(impl->hardware && !impl->produced && !impl->cancelled()){
				// A missing driver or unsupported profile must not prevent playback.
				impl->hardware=false;
				if(impl->startClip(error,impl->seekOrigin))return next(error);
				return {};
			}
			if (offset || count != -1 || !impl->clip.succeeded())
				error = "FFmpeg could not decode a complete 16-bit frame";
			return {};
		}
		offset += count;
	}
	impl->drainTiming();
	++impl->produced;
	if(upload){
		upload->waitUs+=std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now()-readStart).count();
		++upload->decoded;
	}
	if(pixels->mapped)++decoderMapped;
	if (!impl->timing.empty()) {
		const auto timing = impl->timing.front();
		impl->timing.pop_front();
		return {std::move(pixels), timing.pts, timing.duration};
	}
	const auto pts = impl->nextTimestamp;
	impl->nextTimestamp += impl->frameDuration;
	return {std::move(pixels), pts, impl->frameDuration};
}

bool FfmpegDecoder::rewind(std::string& error) {
	return seek({}, error);
}

std::chrono::nanoseconds FfmpegDecoder::duration() const { return impl->clipDuration; }

bool FfmpegDecoder::seek(std::chrono::nanoseconds time, std::string& error) {
	error.clear();
	return impl->startClip(error, time);
}

struct VideoEncoder::Implementation {
	std::atomic<bool> cancelled{false};
	Process encoder;
	RecordingFormat format;
	std::filesystem::path destination;
	std::filesystem::path staging;
	std::vector<uint16_t> planar;
	std::filesystem::path audioPath, muxPath, bufferPath;
	std::ofstream buffer;
	std::vector<uint64_t> runs;

	bool sendFrame(std::string& error) {
		if (encoder.write(planar.data(), planar.size() * sizeof(uint16_t), &cancelled))
			return true;
		error = format.codec == RecordingCodec::HevcNvenc ? "NVENC failed - try CPU" : "FFmpeg stopped accepting frames";
		return false;
	}

	std::ofstream audio;
	uint64_t frames = 0;

	const wchar_t* container() const {
		if (isWebm(format.codec)) return L"webm";
		if (isHevc(format.codec)) return L"mp4";
		if (isProRes(format.codec)) return L"mov";
		return L"matroska";
	}

	bool temporary(std::filesystem::path& path) {
		auto folder = format.workDirectory.empty() ? destination.parent_path() : std::filesystem::u8path(format.workDirectory);
		return tempFile(folder, path);
	}

	static bool tempFile(const std::filesystem::path& folder, std::filesystem::path& path) {
#ifdef _WIN32
		wchar_t name[MAX_PATH]{};
		if (!GetTempFileNameW(folder.c_str(), L"scc", 0, name))
			return false;
		path = name;
#else
		auto name = (folder / "sc-XXXXXX").string();
		int fd = mkstemp(name.data());
		if (fd < 0) return false;
		::close(fd);
		path = name;
#endif
		return true;
	}

	~Implementation() {
		encoder.close(true);
		audio.close();
		std::error_code error;
		buffer.close();
		for (const auto* path : {&staging, &audioPath, &muxPath, &bufferPath})
			if (!path->empty())
				std::filesystem::remove(*path, error);
	}
};

VideoEncoder::VideoEncoder() : impl(std::make_unique<Implementation>()) {}
VideoEncoder::~VideoEncoder() = default;

bool VideoEncoder::open(const std::string& path, RecordingFormat format, std::string& error) {
	const auto executable = findExecutable(L"ffmpeg.exe");
	if (executable.empty()) {
		error = "FFmpeg was not found on PATH";
		return false;
	}
	if (format.size.width < 1 || format.size.height < 1 || format.size.width > dimensionLimit
		|| format.size.height > dimensionLimit || (format.bits != 10 && format.bits != 12)
		|| format.rate.denominator <= 0 || format.rate.fps() < 1. || format.rate.fps() > 60.) {
		error = "Unsupported recording format";
		return false;
	}
	impl->format = format;
	impl->destination = std::filesystem::u8path(path);
	std::error_code statError;
	if (std::filesystem::exists(impl->destination, statError) || statError) {
		error = "Choose a new recording filename";
		return false;
	}
	if (!impl->temporary(impl->staging)) {
		error = "Could not create video file";
		return false;
	}
	if (!format.bufferDirectory.empty()) {
		const auto directory = std::filesystem::u8path(format.bufferDirectory);
		if (!impl->tempFile(directory, impl->bufferPath)) {
			error = "Check SSD buffer folder";
			return false;
		}
		impl->buffer.open(impl->bufferPath, std::ios::binary);
		if (!impl->buffer) {
			error = "Cannot open SSD buffer";
			return false;
		}
	}
	if (format.sampleRate > 0) {
		if (!impl->temporary(impl->audioPath) || !impl->temporary(impl->muxPath)) {
			error = "Could not create audio file";
			return false;
		}
		impl->audio.open(impl->audioPath, std::ios::binary);
		if (!impl->audio) {
			error = "Could not open audio file";
			return false;
		}
	}
	const bool alpha = recordsAlpha(format.codec);
	const std::wstring pixelFormat = format.gpuPlanes ? L"yuv444p16le" : (alpha ? L"gbrap" : L"gbrp") + std::to_wstring(format.bits) + L"le";
	const std::wstring size = std::to_wstring(format.size.width) + L"x" + std::to_wstring(format.size.height);
	const std::wstring rate = std::to_wstring(format.rate.numerator) + L"/" + std::to_wstring(format.rate.denominator);
	std::vector<std::wstring> args{L"-nostdin", L"-hide_banner", L"-loglevel", L"error", L"-y",
		L"-f", L"rawvideo", L"-pixel_format", pixelFormat, L"-video_size", size, L"-framerate", rate,
		L"-i", L"pipe:0", L"-an"};
	if (format.codec == RecordingCodec::Ffv1 || format.codec == RecordingCodec::Ffv1Alpha) {
		args.insert(args.end(), {L"-c:v", L"ffv1", L"-level", L"3", L"-coder", L"1", L"-slicecrc", L"1", L"-color_range", L"pc"});
	} else {
		if (!format.gpuPlanes)
			args.insert(args.end(), {L"-vf", L"scale=out_color_matrix=bt709:out_range=tv"});
		args.insert(args.end(), {L"-colorspace", L"bt709", L"-color_range", L"tv"});
		if (isWebm(format.codec)) {
			args.insert(args.end(), {L"-c:v",L"libvpx-vp9",L"-deadline",L"realtime",L"-cpu-used",L"5",
				L"-row-mt",L"1",L"-threads",L"8",L"-tile-columns",L"2",L"-lag-in-frames",L"0",
				L"-auto-alt-ref",L"0",L"-crf",L"20",L"-b:v",L"0",L"-pix_fmt",
				alpha ? L"yuva420p" : format.bits==12 ? L"yuv420p12le" : L"yuv420p10le"});
		} else if (format.codec == RecordingCodec::HevcNvenc) {
			if (format.bits != 10) {
				error = "NVENC requires 10 bit";
				return false;
			}
			// NVENC takes 10-bit 4:4:4 in the high bits of 16-bit surfaces.
			args.insert(args.end(), {L"-c:v", L"hevc_nvenc", L"-profile:v", L"rext", L"-preset", L"p3",
				L"-tune", L"ll", L"-rc", L"vbr", L"-cq", L"16", L"-b:v", L"0", L"-tag:v", L"hvc1",
				L"-pix_fmt", L"yuv444p16le"});
		} else if (format.codec == RecordingCodec::Hevc) {
			args.insert(args.end(), {L"-c:v", L"libx265", L"-preset", L"ultrafast", L"-crf", L"16", L"-tag:v", L"hvc1",
				L"-x265-params", L"log-level=error:pools=4", L"-pix_fmt", format.bits == 10 ? L"yuv444p10le" : L"yuv444p12le"});
		} else if (format.codec == RecordingCodec::ProRes4444) {
			if (format.bits != 10) {
				error = "ProRes 4444 needs 10-bit input";
				return false;
			}
			args.insert(args.end(), {L"-c:v", L"prores_ks", L"-profile:v", L"4444", L"-pix_fmt", L"yuva444p10le",
				L"-alpha_bits", L"16"});
		} else {
			if (format.bits != 10 || format.size.width % 2) {
				error = "ProRes needs 10 bit, even width";
				return false;
			}
			args.insert(args.end(), {L"-c:v", L"prores_ks", L"-profile:v", L"3", L"-pix_fmt", L"yuv422p10le"});
		}
	}
	args.insert(args.end(), {L"-f", impl->container(), pathArgument(impl->staging)});
	if (!impl->encoder.start(executable, args, true)) {
		error = "Could not start video encoder";
		return false;
	}
	impl->planar.resize(static_cast<size_t>(format.size.width) * format.size.height * (alpha ? 4 : 3));
	return true;
}

bool VideoEncoder::write(const std::vector<uint16_t>& rgba, std::string& error) {
	const auto& format = impl->format;
	const size_t planeSize = static_cast<size_t>(format.size.width) * format.size.height;
	if (rgba.size() != planeSize * 4) {
		error = "Recording frame has the wrong size";
		return false;
	}
	uint16_t* green = impl->planar.data();
	uint16_t* blue = green + planeSize;
	uint16_t* red = blue + planeSize;
	const uint32_t maxValue = (1u << format.bits) - 1;
	uint16_t* alpha = recordsAlpha(format.codec) ? red + planeSize : nullptr;
	const auto quantize = [maxValue](uint32_t value) {
		return static_cast<uint16_t>((value * maxValue + 32767) / 65535);
	};
	for (int y = format.size.height - 1; y >= 0; --y) {
		const uint16_t* row = rgba.data() + static_cast<size_t>(y) * format.size.width * 4;
		for (int x = 0; x < format.size.width; ++x, row += 4) {
			if (alpha) {
				// Straight alpha keeps RGB intact even at zero opacity.
				*red++ = quantize(row[0]);
				*green++ = quantize(row[1]);
				*blue++ = quantize(row[2]);
				*alpha++ = quantize(row[3]);
			} else {
				const uint32_t opacity = row[3];
				*red++ = quantize((row[0] * opacity + 32767) / 65535);
				*green++ = quantize((row[1] * opacity + 32767) / 65535);
				*blue++ = quantize((row[2] * opacity + 32767) / 65535);
			}
		}
	}
	return commitFrame(error);
}

bool VideoEncoder::writePlanes(std::vector<uint16_t>& planes, std::string& error) {
	if (planes.size() != impl->planar.size()) {
		error = "Incorrect capture planes";
		return false;
	}
	planes.swap(impl->planar);
	return commitFrame(error);
}

bool VideoEncoder::commitFrame(std::string& error) {
	if (impl->buffer.is_open()) {
		const size_t bytes = impl->planar.size() * sizeof(uint16_t);
		if (impl->runs.size() % 8 == 0) {
			std::error_code ec;
			const auto space = std::filesystem::space(impl->bufferPath.parent_path(), ec);
			if (ec || space.available < (1ull << 30) + 8ull * bytes) {
				error = "SSD buffer space low";
				return false;
			}
		}
		if (!impl->buffer.write(reinterpret_cast<const char*>(impl->planar.data()), bytes)) {
			error = "SSD buffer write failed";
			return false;
		}
		impl->runs.push_back(1);
	} else if (!impl->sendFrame(error))
		return false;
	++impl->frames;
	return true;
}

bool VideoEncoder::repeat(std::string& error) {
	if (impl->buffer.is_open()) {
		if (impl->runs.empty()) {
			error = "No frame to repeat";
			return false;
		}
		++impl->runs.back();
	} else if (!impl->sendFrame(error))
		return false;
	++impl->frames;
	return true;
}

bool VideoEncoder::writeAudio(const float* stereo, size_t frames, std::string& error) {
	if (!impl->audio.write(reinterpret_cast<const char*>(stereo), frames * 2 * sizeof(float))) {
		error = "Could not write audio";
		return false;
	}
	return true;
}

void VideoEncoder::cancel(){impl->cancelled.store(true);}

bool VideoEncoder::finish(std::string& error) {
	if (impl->buffer.is_open()) {
		impl->buffer.close();
		std::ifstream input(impl->bufferPath, std::ios::binary);
		for (const auto count : impl->runs) {
			if (!impl->buffer || !input.read(reinterpret_cast<char*>(impl->planar.data()), impl->planar.size() * sizeof(uint16_t))) {
				error = "SSD buffer read failed";
				return false;
			}
			for (uint64_t i = 0; i < count; ++i)
				if (!impl->sendFrame(error))
					return false;
		}
	}
	if (!impl->encoder.finish(30000,&impl->cancelled)) {
		error = impl->format.codec == RecordingCodec::HevcNvenc ? "NVENC failed - try CPU" : "FFmpeg could not finish the recording";
		return false;
	}
	const auto& format = impl->format;
	auto* result = &impl->staging;
	if (format.sampleRate > 0) {
		impl->audio.close();
		if (!impl->audio) {
			error = "Could not finalize audio";
			return false;
		}
		std::wostringstream durStream;
		durStream.imbue(std::locale::classic());
		durStream << std::fixed << (impl->frames / format.rate.fps());
		const auto duration = durStream.str();
		std::vector<std::wstring> args{L"-nostdin", L"-loglevel", L"error", L"-y",
			L"-i", pathArgument(impl->staging), L"-f", L"f32le", L"-ar", std::to_wstring(format.sampleRate), L"-ac", L"2",
			L"-i", pathArgument(impl->audioPath), L"-map", L"0:v:0", L"-map", L"1:a:0", L"-c:v", L"copy",
			L"-af", L"apad", L"-t", duration};
		if (isWebm(format.codec))
			args.insert(args.end(),{L"-c:a",L"libopus",L"-ar",L"48000",L"-b:a",L"192k"});
		else if (isHevc(format.codec))
			args.insert(args.end(), {L"-c:a", L"aac", L"-ar", L"48000", L"-b:a", L"256k"});
		else
			args.insert(args.end(), {L"-c:a", L"pcm_s24le"});
		args.insert(args.end(), {L"-f", impl->container(), pathArgument(impl->muxPath)});
		Process mux;
		if (!mux.start(findExecutable(L"ffmpeg.exe"), args) || !mux.finish(600000,&impl->cancelled)) {
			error = "Could not combine audio + video";
			return false;
		}
		result = &impl->muxPath;
	}
	if(impl->cancelled.load()){error="Render cancelled";return false;}
#ifdef _WIN32
	if (!MoveFileExW(result->c_str(), impl->destination.c_str(), MOVEFILE_WRITE_THROUGH | MOVEFILE_COPY_ALLOWED)) {
#else
	// Publish only to a new name. Never overwrite an existing recording.
	bool published = (::link(result->c_str(), impl->destination.c_str()) == 0);
	bool unlinked = false;
	if (!published && (errno == EPERM || errno == ENOTSUP || errno == EOPNOTSUPP || errno == EINVAL || errno == EXDEV)) {
		const int linkErr = errno;
		std::error_code ec;
		if (!std::filesystem::exists(std::filesystem::u8path(impl->destination), ec) && !ec) {
			if (linkErr == EXDEV) {
				published = std::filesystem::copy_file(std::filesystem::u8path(*result),
					std::filesystem::u8path(impl->destination), std::filesystem::copy_options::none, ec) && !ec;
			} else if (::rename(result->c_str(), impl->destination.c_str()) == 0) {
				published = true;
				unlinked = true;
			}
		}
	}
	if (!published) {
#endif
		error = "Could not save to the selected filename";
		return false;
	}
#ifndef _WIN32
	if (!unlinked)
		::unlink(result->c_str());
#endif
	result->clear();
	return true;
}

} // namespace video
