#pragma once
#include <string>
#include <vector>

struct GitHubDomain {
    std::string domain;
    std::string description;
};

const std::vector<GitHubDomain>& getGitHubDomains();
