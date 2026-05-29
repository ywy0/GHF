#include "hosts_file.h"
#include <windows.h>
#include <fstream>
#include <sstream>
#include <ctime>
#include <iomanip>
#include <cstdlib>

const char* HostsFile::START_MARKER = "# >>> GHF-START";
const char* HostsFile::END_MARKER   = "# <<< GHF-END <<<";

std::string HostsFile::path() {
    char sysRoot[MAX_PATH];
    GetSystemDirectoryA(sysRoot, MAX_PATH);
    // system32 drivers etc hosts
    return std::string(sysRoot) + "\\drivers\\etc\\hosts";
}

HostsFile::HostsFile() {
    read();
}

void HostsFile::read() {
    std::ifstream f(path());
    if (!f.is_open()) return;
    std::ostringstream oss;
    oss << f.rdbuf();
    content_ = oss.str();
}

void HostsFile::write(const std::string& newContent) const {
    std::ofstream f(path(), std::ios::trunc);
    if (!f.is_open()) return;
    f << newContent;
}

void HostsFile::backup() const {
    const char* appData = getenv("APPDATA");
    if (!appData) return;

    std::string ghfDir = std::string(appData) + "\\GHF";
    std::string dir = ghfDir + "\\backups";
    CreateDirectoryA(ghfDir.c_str(), nullptr);
    CreateDirectoryA(dir.c_str(), nullptr);

    auto t = std::time(nullptr);
    std::ostringstream fname;
    fname << dir
          << "\\hosts.backup."
          << std::put_time(std::localtime(&t), "%Y%m%d_%H%M%S");

    std::ifstream src(path(), std::ios::binary);
    std::ofstream dst(fname.str(), std::ios::binary);
    dst << src.rdbuf();
}

std::vector<HostsEntry> HostsFile::getGhfEntries() const {
    std::vector<HostsEntry> entries;

    auto startPos = content_.find(START_MARKER);
    if (startPos == std::string::npos) return entries;

    auto endPos = content_.find(END_MARKER, startPos);
    if (endPos == std::string::npos) return entries;

    // Parse lines between markers
    std::string block = content_.substr(
        content_.find('\n', startPos) + 1,
        endPos - content_.find('\n', startPos) - 1);

    std::istringstream iss(block);
    std::string line;
    while (std::getline(iss, line)) {
        if (line.empty() || line[0] == '#') continue;

        std::istringstream liss(line);
        std::string ip, host;
        if (liss >> ip >> host) {
            entries.push_back({ip, host});
        }
    }
    return entries;
}

void HostsFile::writeGhfEntries(const std::vector<HostsEntry>& entries) {
    backup();

    auto startPos = content_.find(START_MARKER);
    auto endPos = content_.find(END_MARKER, startPos);

    std::ostringstream block;
    auto t = std::time(nullptr);
    char timeBuf[64];
    std::strftime(timeBuf, sizeof(timeBuf), "%Y-%m-%d %H:%M:%S", std::localtime(&t));

    block << START_MARKER << " — " << timeBuf << " <<<\n";
    for (const auto& e : entries) {
        block << e.ip << "  " << e.hostname << "\n";
    }
    block << END_MARKER << "\n";

    if (startPos != std::string::npos && endPos != std::string::npos) {
        // Replace existing block (including the trailing newline)
        content_.replace(startPos, endPos - startPos + strlen(END_MARKER) + 1, block.str());
    } else {
        // Append at end
        if (!content_.empty() && content_.back() != '\n') content_ += "\n";
        content_ += "\n" + block.str() + "\n";
    }

    write(content_);
}

void HostsFile::removeGhfEntries() {
    auto startPos = content_.find(START_MARKER);
    if (startPos == std::string::npos) return;

    auto endPos = content_.find(END_MARKER, startPos);
    if (endPos == std::string::npos) return;

    backup();

    // Erase from start marker to end marker + newline
    size_t eraseEnd = endPos + strlen(END_MARKER);
    // Also eat the newline before the marker if it's a blank line
    if (startPos >= 2 && content_[startPos - 1] == '\n' && content_[startPos - 2] == '\n') {
        startPos--;
    }
    if (eraseEnd < content_.size() && content_[eraseEnd] == '\n') {
        eraseEnd++;
    }

    content_.erase(startPos, eraseEnd - startPos);
    write(content_);
}
