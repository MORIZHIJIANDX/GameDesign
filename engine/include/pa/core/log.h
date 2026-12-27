#pragma once
#include <string>
#include <vector>
#include <mutex>
#include <cstdio>

namespace pa {

enum class LogLevel { Info, Warn, Error };

struct LogEntry {
    LogLevel level = LogLevel::Info;
    std::string message;
};

class Logger {
public:
    static Logger& instance() {
        static Logger inst;
        return inst;
    }

    void log(LogLevel lvl, const std::string& msg) {
        std::lock_guard<std::mutex> lock(m_mutex);
        const char* tag = (lvl == LogLevel::Error) ? "[ERR] " : (lvl == LogLevel::Warn ? "[WRN] " : "[INF] ");
        std::fprintf(stderr, "%s%s\n", tag, msg.c_str());
        std::fflush(stderr);
        if (m_entries.size() > 300) {
            m_entries.erase(m_entries.begin());
        }
        m_entries.push_back({lvl, msg});
    }

    std::vector<LogEntry> snapshot() const {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_entries;
    }

    void clear() {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_entries.clear();
    }

private:
    mutable std::mutex m_mutex;
    std::vector<LogEntry> m_entries;
};

inline void logInfo(const std::string& m) { Logger::instance().log(LogLevel::Info, m); }
inline void logWarn(const std::string& m) { Logger::instance().log(LogLevel::Warn, m); }
inline void logError(const std::string& m) { Logger::instance().log(LogLevel::Error, m); }

} // namespace pa
