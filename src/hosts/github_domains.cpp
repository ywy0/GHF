#include "github_domains.h"

const std::vector<GitHubDomain>& getGitHubDomains() {
    static const std::vector<GitHubDomain> domains = {
        {"github.com",                 "GitHub main"},
        {"api.github.com",             "GitHub API"},
        {"raw.githubusercontent.com",  "Raw content"},
        {"gist.github.com",            "Gist"},
        {"codeload.github.com",        "Code download"},
        {"github.githubassets.com",    "Assets CDN"},
        {"avatars.githubusercontent.com", "Avatar images"},
        {"objects.githubusercontent.com", "LFS objects"},
        {"github.global.ssl.fastly.net", "Fastly CDN"},
    };
    return domains;
}
