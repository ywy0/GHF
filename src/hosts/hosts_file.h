#pragma once
#include <string>
#include <vector>

struct HostsEntry {
    std::string ip;
    std::string hostname;
};

class HostsFile {
public:
    HostsFile();

    std::vector<HostsEntry> getGhfEntries() const;
    void writeGhfEntries(const std::vector<HostsEntry>& entries);
    void removeGhfEntries();
    void backup() const;

    static std::string path();

private:
    std::string content_;
    void read();
    void write(const std::string& newContent) const;

    static const char* START_MARKER;
    static const char* END_MARKER;
};
