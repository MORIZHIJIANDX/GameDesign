#include <winsock2.h>
#include <ws2tcpip.h>
#include <pa/agent/agent_server.h>
#include <pa/core/log.h>
#include <sstream>

namespace pa {

AgentHttpServer::~AgentHttpServer() {
    stop();
}

bool AgentHttpServer::start(uint16_t port) {
    if (m_running) return true;
    WSADATA wsa{};
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
        logWarn("WSAStartup failed; Agent HTTP server disabled.");
        return false;
    }
    m_wsaInit = true;

    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == INVALID_SOCKET) return false;

    int opt = 1;
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&opt), sizeof(opt));

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);

    if (bind(s, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == SOCKET_ERROR) {
        logWarn("Agent HTTP bind failed on 127.0.0.1:" + std::to_string(port) + " (port busy?).");
        closesocket(s);
        return false;
    }
    if (listen(s, 8) == SOCKET_ERROR) {
        closesocket(s);
        return false;
    }

    u_long nonBlocking = 1;
    ioctlsocket(s, FIONBIO, &nonBlocking);

    m_listenSock = static_cast<uintptr_t>(s);
    m_port = port;
    m_running = true;
    logInfo("AI-Agent HTTP JSON Server listening on http://127.0.0.1:" + std::to_string(port));
    return true;
}

void AgentHttpServer::stop() {
    if (m_listenSock != ~static_cast<uintptr_t>(0)) {
        closesocket(static_cast<SOCKET>(m_listenSock));
        m_listenSock = ~static_cast<uintptr_t>(0);
    }
    if (m_wsaInit) {
        WSACleanup();
        m_wsaInit = false;
    }
    m_running = false;
}

void AgentHttpServer::poll(const CommandHandler& handler) {
    if (!m_running) return;
    SOCKET ls = static_cast<SOCKET>(m_listenSock);

    for (int iter = 0; iter < 8; ++iter) {
        SOCKET client = accept(ls, nullptr, nullptr);
        if (client == INVALID_SOCKET) break;

        // Short blocking timeout on client read so full HTTP request arrives cleanly
        u_long blocking = 0;
        ioctlsocket(client, FIONBIO, &blocking);
        DWORD tv = 250;
        setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&tv), sizeof(tv));

        std::string req;
        char buf[4096];
        size_t expectedTotal = 0;
        size_t headerEnd = std::string::npos;
        while (true) {
            int n = recv(client, buf, sizeof(buf), 0);
            if (n <= 0) break;
            req.append(buf, n);
            if (headerEnd == std::string::npos) {
                headerEnd = req.find("\r\n\r\n");
                if (headerEnd != std::string::npos) {
                    size_t clPos = req.find("Content-Length:");
                    if (clPos == std::string::npos) clPos = req.find("content-length:");
                    size_t contentLen = 0;
                    if (clPos != std::string::npos && clPos < headerEnd) {
                        contentLen = std::strtoul(req.c_str() + clPos + 15, nullptr, 10);
                    }
                    expectedTotal = headerEnd + 4 + contentLen;
                }
            }
            if (headerEnd != std::string::npos && req.size() >= expectedTotal) break;
            if (req.size() > 1024 * 1024) break;
        }

        std::string method = "GET", path = "/";
        std::string bodyStr;
        if (!req.empty()) {
            std::istringstream iss(req);
            iss >> method >> path;
            if (headerEnd != std::string::npos && headerEnd + 4 < req.size()) {
                bodyStr = req.substr(headerEnd + 4);
            }
        }

        nlohmann::json bodyJson = nlohmann::json::object();
        if (!bodyStr.empty()) {
            try {
                bodyJson = nlohmann::json::parse(bodyStr);
            } catch (...) {
                bodyJson = nlohmann::json::object();
            }
        }

        nlohmann::json respJson = handler(method, path, bodyJson);
        std::string outBody = respJson.dump();
        std::ostringstream oss;
        oss << "HTTP/1.1 200 OK\r\n"
            << "Content-Type: application/json; charset=utf-8\r\n"
            << "Access-Control-Allow-Origin: *\r\n"
            << "Content-Length: " << outBody.size() << "\r\n"
            << "Connection: close\r\n\r\n"
            << outBody;
        std::string rawResp = oss.str();
        send(client, rawResp.data(), static_cast<int>(rawResp.size()), 0);
        closesocket(client);
    }
}

} // namespace pa
