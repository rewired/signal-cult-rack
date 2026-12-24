#pragma once

#include <atomic>
#include <chrono>
#include <cstdlib>
#include <fcntl.h>
#include <filesystem>
#include <poll.h>
#include <signal.h>
#include <spawn.h>
#include <sstream>
#include <sys/socket.h>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>
#include <vector>
#ifdef __APPLE__
#include <crt_externs.h>
#endif

namespace video {
bool writableDirectory(const std::filesystem::path& path) {
	std::error_code ec;
	return std::filesystem::is_directory(path, ec) && access(path.c_str(), W_OK | X_OK) == 0;
}

namespace posixMedia {
using DWORD = uint32_t;
using Clock = std::chrono::steady_clock;
// POSIX wchar_t holds Unicode code points. Convert via UTF-32 so that the
// process locale cannot change FFmpeg file names.
inline std::string utf8Argument(const std::wstring& value) {
	static_assert(sizeof(wchar_t) == sizeof(char32_t));
	return std::filesystem::path(std::u32string(value.begin(), value.end())).native();
}
inline void Sleep(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }
inline std::wstring pathArgument(const std::filesystem::path& path) {
	const auto text = path.u32string();
	return std::wstring(text.begin(), text.end());
}

inline std::filesystem::path findExecutable(const wchar_t* name) {
	auto tool = std::filesystem::path(utf8Argument(name)).stem();
	const char* path = std::getenv("PATH");
	std::istringstream paths(std::string(path ? path : "") + ":/opt/homebrew/bin:/usr/local/bin:/usr/bin");
	std::string dir;
	while (std::getline(paths, dir, ':')) {
		auto file = std::filesystem::path(dir) / tool;
		std::error_code ec;
		if (file.is_absolute() && std::filesystem::is_regular_file(file, ec) && !access(file.c_str(), X_OK))
			return file;
	}
	return {};
}

// Socket pairs allow per-write SIGPIPE suppression without changing Rack's signal handlers.
class Process {
	int input = -1, output = -1, diagnostics = -1;
	pid_t child = -1;
	bool success = false;

	static void release(int& fd) {
		if (fd >= 0) ::close(fd);
		fd = -1;
	}

	static int receive(int fd, void* buffer, size_t capacity) {
		auto count = recv(fd, buffer, capacity, MSG_DONTWAIT);
		if (count < 0) return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR ? 0 : -2;
		return count ? int(count) : -1;
	}

public:
	Process() = default;
	Process(const Process&) = delete;
	Process& operator=(const Process&) = delete;
	~Process() { close(); }

	void closeInput() { release(input); }
	void close(bool waitForFiles = false) {
		if (child > 0 && waitForFiles) finish(1500);
		if (child > 0) {
			kill(child, SIGKILL);
			while (waitpid(child, nullptr, 0) < 0 && errno == EINTR) {}
			child = -1;
		}
		closeInput();
		release(output);
		release(diagnostics);
		success = false;
	}

	bool start(const std::filesystem::path& executable, const std::vector<std::wstring>& args,
	           bool feedStdin = false, bool = false) {
		close();
		if (executable.empty()) return false;
		std::vector<std::string> strings{executable.string()};
		for (auto& arg : args) strings.push_back(utf8Argument(arg));
		std::vector<char*> argv;
		for (auto& s : strings) argv.push_back(s.data());
		argv.push_back(nullptr);

		posix_spawn_file_actions_t actions;
		if (posix_spawn_file_actions_init(&actions)) return false;
		int ends[3] = {-1, -1, -1};
		int* parent[] = {&input, &output, &diagnostics};
		bool ok = true;
		for (int i = 0; i < 3 && ok; ++i) {
			int pair[2];
#ifdef __APPLE__
			if (socketpair(AF_UNIX, SOCK_STREAM, 0, pair)) { ok = false; break; }
#else
			if (socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, pair)) { ok = false; break; }
#endif
			*parent[i] = pair[0];
			ends[i] = pair[1];
			ok = pair[0] > 2 && pair[1] > 2 &&
			     !fcntl(pair[0], F_SETFD, FD_CLOEXEC) && !fcntl(pair[1], F_SETFD, FD_CLOEXEC) &&
			     !posix_spawn_file_actions_adddup2(&actions, pair[1], i);
		}
#ifdef __APPLE__
		int yes = 1;
		ok = ok && !setsockopt(input, SOL_SOCKET, SO_NOSIGPIPE, &yes, sizeof(yes));
		auto env = *_NSGetEnviron();
#else
		auto env = environ;
#endif
		pid_t pid;
		ok = ok && !posix_spawn(&pid, executable.c_str(), &actions, nullptr, argv.data(), env);
		posix_spawn_file_actions_destroy(&actions);
		for (int& fd : ends) release(fd);
		if (!ok) { close(); return false; }
		child = pid;
		if (!feedStdin) closeInput();
		return true;
	}

	int readStdout(void* buffer, size_t size) const { return receive(output, buffer, size); }
	int readStderr(void* buffer, size_t size) const { return receive(diagnostics, buffer, size); }

	template<class Pump>
	int readVideo(void* buffer, size_t size, Pump pump) const {
		pollfd fd{output, POLLIN, 0};
		do {
			int n = readStdout(buffer, size);
			if (n) return n;
			poll(&fd, 1, 8);
		} while (pump());
		return -3;
	}

	bool write(const void* data, size_t bytes, const std::atomic<bool>* cancelled = nullptr, DWORD stallMs = 30000) {
		auto p = static_cast<const char*>(data);
		auto deadline = Clock::now() + std::chrono::milliseconds(stallMs);
		pollfd fd{input, POLLOUT, 0};
		while (bytes) {
			if ((cancelled && cancelled->load()) || Clock::now() >= deadline) return false;
			char buffer[4096];
			readStderr(buffer, sizeof(buffer));
			auto n = send(input, p, bytes, MSG_DONTWAIT | MSG_NOSIGNAL);
			if (n > 0) {
				bytes -= n;
				p += n;
				deadline = Clock::now() + std::chrono::milliseconds(stallMs);
			} else if (n < 0 && (errno == EAGAIN || errno == EINTR || errno == EWOULDBLOCK))
				poll(&fd, 1, 10);
			else return false;
		}
		return true;
	}

	bool finish(uint64_t timeout = 30000, const std::atomic<bool>* cancelled = nullptr) {
		closeInput();
		auto deadline = Clock::now() + std::chrono::milliseconds(timeout);
		while (child > 0) {
			char buffer[4096];
			readStderr(buffer, sizeof(buffer));
			int status = 0;
			auto r = waitpid(child, &status, WNOHANG);
			if (r > 0 || (r < 0 && errno != EINTR)) {
				child = -1;
				success = r > 0 && WIFEXITED(status) && WEXITSTATUS(status) == 0;
				break;
			}
			if ((cancelled && cancelled->load()) || Clock::now() >= deadline) return false;
			Sleep(5);
		}
		return success;
	}
	bool succeeded() { return finish(1000); }
};
} // namespace posixMedia
} // namespace video
