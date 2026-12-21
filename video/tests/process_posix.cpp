#include "../src/process_posix.hpp"
#include <cassert>
#include <cstring>

int main() {
	using namespace video::posixMedia;
	Process p;
	assert(p.start("/bin/cat", {}, true, true));
	const char message[] = "Signal Cult";
	assert(p.write(message, sizeof(message)));
	p.closeInput();
	char data[128]{};
	auto deadline = Clock::now() + std::chrono::seconds(2);
	auto pump = [&] { return Clock::now() < deadline; };
	assert(p.readVideo(data, sizeof(data), pump) == sizeof(message));
	assert(!memcmp(data, message, sizeof(message)));
	assert(p.readVideo(data, sizeof(data), pump) == -1);
	assert(p.succeeded());
	assert(p.start("/bin/sleep", {L"10"}));
	assert(p.readVideo(data, sizeof(data), [] { return false; }) == -3);
	p.close();
	assert(p.start("/bin/echo", {pathArgument("München & 東京.mov")}));
	deadline = Clock::now() + std::chrono::seconds(2);
	int n = p.readVideo(data, sizeof(data), pump);
	assert(n > 0 && std::string(data, n) == "München & 東京.mov\n");
	assert(p.succeeded());
}
