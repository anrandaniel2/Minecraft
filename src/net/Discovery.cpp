#include "net/RakNet.h"
#include "core/Log.h"

#include <arpa/inet.h>
#include <sys/socket.h>
#include <unistd.h>
#include <poll.h>
#include <chrono>
#include <vector>
#include <string>

namespace obsidian::net {

std::vector<RakNet::PingResult> discoverLanServers(int timeoutMs) {
    std::vector<RakNet::PingResult> results;
    int fd = ::socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) return results;
    int broadcast = 1;
    setsockopt(fd, SOL_SOCKET, SO_BROADCAST, &broadcast, sizeof(broadcast));

    std::vector<uint8_t> ping;
    ping.push_back(0x01);
    for (int i = 0; i < 8; ++i) ping.push_back(0);
    const uint8_t magic[16] = {0x00,0xff,0xff,0x00,0xfe,0xfe,0xfe,0xfe,
                               0xfd,0xfd,0xfd,0xfd,0x12,0x34,0x56,0x78};
    ping.insert(ping.end(), magic, magic + 16);
    for (int i = 0; i < 8; ++i) ping.push_back(0);

    sockaddr_in dst{};
    dst.sin_family = AF_INET;
    dst.sin_port = htons(19132);
    inet_pton(AF_INET, "255.255.255.255", &dst.sin_addr);
    sendto(fd, ping.data(), ping.size(), 0, reinterpret_cast<sockaddr*>(&dst), sizeof(dst));

    std::vector<uint8_t> buf(2048);
    auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
    while (std::chrono::steady_clock::now() < deadline) {
        auto rem = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - std::chrono::steady_clock::now()).count();
        pollfd p{fd, POLLIN, 0};
        if (poll(&p, 1, int(rem)) <= 0) break;
        sockaddr_in from{}; socklen_t flen = sizeof(from);
        ssize_t n = recvfrom(fd, buf.data(), buf.size(), 0, reinterpret_cast<sockaddr*>(&from), &flen);
        if (n < 35 || buf[0] != 0x1c) continue;
        RakNet::PingResult r;
        r.ok = true;
        uint64_t guid = 0;
        for (int i = 0; i < 8; ++i) guid |= uint64_t(buf[9 + i]) << (i * 8);
        r.serverGuid = static_cast<int64_t>(guid);
        uint16_t len = (uint16_t(buf[33]) << 8) | buf[34];
        if (len > 0 && 35 + len <= size_t(n))
            r.motd.assign(reinterpret_cast<const char*>(buf.data() + 35), len);
        size_t pos = 0;
        auto field = [&]() -> std::string {
            size_t end = r.motd.find(';', pos);
            std::string s = end == std::string::npos ? r.motd.substr(pos) : r.motd.substr(pos, end - pos);
            pos = end == std::string::npos ? r.motd.size() : end + 1;
            return s;
        };
        std::string motd = field();
        size_t nl = motd.find('\n');
        r.serverName = nl == std::string::npos ? motd : motd.substr(0, nl);
        try { r.protocolVersion = std::uint32_t(std::stoul(field())); } catch (...) {}
        r.gameVersion = field();
        try { r.playerCount = std::stoi(field()); } catch (...) {}
        try { r.maxPlayers = std::stoi(field()); } catch (...) {}
        (void)field(); // server GUID string (matches the binary GUID above)
        char ip[64];
        inet_ntop(AF_INET, &from.sin_addr, ip, sizeof(ip));
        r.serverName += " (" + std::string(ip) + ":" + std::to_string(ntohs(from.sin_port)) + ")";
        bool duplicate = false;
        for (auto& e : results) if (e.serverGuid && e.serverGuid == r.serverGuid) duplicate = true;
        if (!duplicate) results.push_back(std::move(r));
    }
    ::close(fd);
    return results;
}

} // namespace obsidian::net
