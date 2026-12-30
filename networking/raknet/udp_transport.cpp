// OBSIDIAN - POSIX UDP transport implementation.
#include "networking/raknet/udp_transport.h"

#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#include <cstring>

namespace obsidian::net {

PosixUdpSocket::~PosixUdpSocket() {
    if (fd_ >= 0) ::close(fd_);
}

bool PosixUdpSocket::bind(const Endpoint& local) {
    fd_ = ::socket(AF_INET, SOCK_DGRAM, 0);
    if (fd_ < 0) return false;
    int reuse = 1;
    ::setsockopt(fd_, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(local.ip);
    addr.sin_port = htons(local.port);
    if (::bind(fd_, (sockaddr*)&addr, sizeof(addr)) != 0) {
        ::close(fd_);
        fd_ = -1;
        return false;
    }
    socklen_t len = sizeof(addr);
    if (::getsockname(fd_, (sockaddr*)&addr, &len) != 0) {
        ::close(fd_);
        fd_ = -1;
        return false;
    }
    local_ = {ntohl(addr.sin_addr.s_addr), ntohs(addr.sin_port)};
    return true;
}

bool PosixUdpSocket::send_to(const uint8_t* data, size_t size, const Endpoint& to) {
    if (fd_ < 0) return false;
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(to.ip);
    addr.sin_port = htons(to.port);
    ssize_t n = ::sendto(fd_, data, size, 0, (sockaddr*)&addr, sizeof(addr));
    return n == (ssize_t)size;
}

void PosixUdpSocket::poll() {
    if (fd_ < 0 || !recvFn_) return;
    uint8_t buf[65536];
    for (;;) {
        sockaddr_in from{};
        socklen_t fromLen = sizeof(from);
        ssize_t n = ::recvfrom(fd_, buf, sizeof(buf), MSG_DONTWAIT, (sockaddr*)&from, &fromLen);
        if (n <= 0) break;
        Endpoint src{ntohl(from.sin_addr.s_addr), ntohs(from.sin_port)};
        recvFn_(buf, (size_t)n, src);
    }
}

} // namespace obsidian::net
