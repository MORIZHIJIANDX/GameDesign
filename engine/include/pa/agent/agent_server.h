#pragma once
#include <json.hpp>
#include <functional>
#include <string>
#include <cstdint>

namespace pa {

// Loopback 127.0.0.1 HTTP+JSON Control Server for live AI-Agent inspection & manipulation!
// Zero external dependencies (uses Windows Winsock2 non-blocking socket polled on main thread).
class AgentHttpServer {
public:
    using CommandHandler = std::function<nlohmann::json(const std::string& method, const std::string& path, const nlohmann::json& body)>;

    ~AgentHttpServer();
    bool start(uint16_t port);
    void stop();
    // Non-blocking poll on main thread: safely executes pending HTTP requests without multithreaded GPU races!
    void poll(const CommandHandler& handler);

    bool isRunning() const { return m_running; }
    uint16_t port() const { return m_port; }

private:
    uintptr_t m_listenSock = ~static_cast<uintptr_t>(0);
    bool m_running = false;
    bool m_wsaInit = false;
    uint16_t m_port = 17777;
};

} // namespace pa
