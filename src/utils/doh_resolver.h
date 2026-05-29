#pragma once
#include <string>
#include <vector>

std::vector<std::string> resolveDomain(const std::string& domain);
std::string pickBestIp(const std::vector<std::string>& ips, int port = 443);
