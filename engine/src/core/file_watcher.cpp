#include <pa/core/file_watcher.h>

namespace pa {

void FileWatcher::addDirectory(const std::string& dirPath) {
    namespace fs = std::filesystem;
    if (!fs::exists(dirPath)) return;
    m_dirs.push_back(dirPath);
    std::error_code ec;
    for (auto& entry : fs::recursive_directory_iterator(dirPath, ec)) {
        if (entry.is_regular_file(ec)) {
            m_mtimes[entry.path().string()] = entry.last_write_time(ec);
        }
    }
}

std::vector<std::string> FileWatcher::pollChanges() {
    namespace fs = std::filesystem;
    std::vector<std::string> changed;
    std::error_code ec;
    for (const auto& dir : m_dirs) {
        if (!fs::exists(dir, ec)) continue;
        for (auto& entry : fs::recursive_directory_iterator(dir, ec)) {
            if (!entry.is_regular_file(ec)) continue;
            std::string p = entry.path().string();
            auto mt = entry.last_write_time(ec);
            if (ec) continue;
            auto it = m_mtimes.find(p);
            if (it == m_mtimes.end()) {
                m_mtimes[p] = mt;
                changed.push_back(p);
            } else if (it->second != mt) {
                it->second = mt;
                changed.push_back(p);
            }
        }
    }
    return changed;
}

} // namespace pa
