#pragma once
#include <string>
#include <vector>
#include <filesystem>
#include <unordered_map>

namespace pa {

// Lightweight polling + mtime hot-reload watcher (reliable across editors, git, and AI agent atomic writes!)
class FileWatcher {
public:
    void addDirectory(const std::string& dirPath);
    // Returns list of modified file paths since last poll
    std::vector<std::string> pollChanges();

private:
    std::vector<std::string> m_dirs;
    std::unordered_map<std::string, std::filesystem::file_time_type> m_mtimes;
};

} // namespace pa
