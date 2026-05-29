#pragma once
#include <string>
#include <vector>

struct MirrorInfo {
    const char* name;
    const char* prefix; // clone URL prefix
};

// Git clone mirrors
extern const std::vector<MirrorInfo> cloneMirrors;

// Web browse mirrors
extern const std::vector<const char*> webMirrors;

struct MirrorResult {
    const MirrorInfo* mirror;
    std::string cloneUrl;
    int latencyMs;
};

// Probe all mirrors, return results sorted by response time.
// repoPath: "user/repo" or "user/repo.git"
std::vector<MirrorResult> probeMirrors(const std::string& repoPath);

// Build clone URL for a mirror
std::string buildCloneUrl(const MirrorInfo& m, const std::string& repoPath);
