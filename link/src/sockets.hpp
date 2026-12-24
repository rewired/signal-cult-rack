#pragma once
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
using SocketLength = int;
constexpr int sendFlags = 0;
#else
#include <arpa/inet.h>
#include <cerrno>
#include <netinet/tcp.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <unistd.h>
using SOCKET = int;
using SocketLength = socklen_t;
constexpr SOCKET INVALID_SOCKET = -1;
constexpr int sendFlags = MSG_NOSIGNAL;
constexpr int WSAEWOULDBLOCK = EWOULDBLOCK;
constexpr int WSAEINPROGRESS = EINPROGRESS;
inline int WSAGetLastError() { return errno; }
inline void closesocket(SOCKET fd) { ::close(fd); }
inline int ioctlsocket(SOCKET fd, unsigned long op, const unsigned long* value) {
    int flag = int(*value);
    return ioctl(fd, op, &flag);
}
#endif

#include <chrono>
#include <atomic>
#ifndef _WIN32
#include <poll.h>
#endif

inline bool nonblockingSocket(SOCKET s) {
    u_long flag = 1;
    return ioctlsocket(s, FIONBIO, &flag) == 0;
}

// Only peer workers install a cancellation flag. Slice their waits so a
// disconnect interrupts even a partially received message without closing
// a descriptor from another thread.
inline thread_local const std::atomic<bool>* socketRunning = nullptr;
inline bool retrySocket(int error) {
#ifdef _WIN32
    return error == WSAEWOULDBLOCK || error == WSAEINTR;
#else
    return error == EWOULDBLOCK || error == EAGAIN || error == EINTR;
#endif
}
inline int waitSocket(SOCKET s, bool write, std::chrono::steady_clock::time_point deadline) {
    using namespace std::chrono;
    for (;;) {
        if (socketRunning && !socketRunning->load())
            return -1;
        auto left = ceil<microseconds>(deadline - steady_clock::now());
        if (left.count() <= 0)
            return 0;
        if (socketRunning && left > milliseconds(20))
            left = milliseconds(20);
#ifdef _WIN32
        fd_set io, errors;
        FD_ZERO(&io);
        FD_ZERO(&errors);
        FD_SET(s, &io);
        FD_SET(s, &errors);
        timeval timeout{long(left.count() / 1000000), long(left.count() % 1000000)};
        int r = select(0, write ? nullptr : &io, write ? &io : nullptr, &errors, &timeout);
        if (r > 0)
            return FD_ISSET(s, &errors) ? -1 : 1;
        if (r < 0 && WSAGetLastError() != WSAEINTR)
            return -1;
#else
        pollfd io{s, static_cast<short>(write ? POLLOUT : POLLIN), 0};
        int r = ::poll(&io, 1, int(ceil<milliseconds>(left).count()));
        if (r > 0)
            return (io.revents & POLLNVAL) ? -1 : 1;
        if (r < 0 && errno != EINTR)
            return -1;
#endif
    }
}
