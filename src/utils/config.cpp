#include "config.h"
#include <windows.h>
#include <fstream>
#include <sstream>
#include <cstdlib>

Config& Config::instance() {
    static Config cfg;
    return cfg;
}

void Config::ensureDir() {
    const char* appData = getenv("APPDATA");
    if (!appData) return;
    std::string dir = std::string(appData) + "\\GHF";
    CreateDirectoryA(dir.c_str(), nullptr);
    filePath_ = dir + "\\config.json";
}

void Config::load() {
    ensureDir();
    data_.clear();

    // Set defaults first
    data_["proxy_enabled"] = "false";
    data_["proxy_type"]    = "socks5";
    data_["proxy_address"] = "127.0.0.1:7890";
    data_["sni_port"]      = "443";
    data_["sni_listen"]    = "127.0.0.1";
    data_["lang"]          = "en";

    std::ifstream f(filePath_);
    if (!f.is_open()) return;

    std::string content((std::istreambuf_iterator<char>(f)),
                         std::istreambuf_iterator<char>());

    // Minimal JSON parsing: find "key": "value" pairs, override defaults
    size_t pos = 0;
    while (pos < content.size()) {
        size_t keyStart = content.find('"', pos);
        if (keyStart == std::string::npos) break;
        size_t keyEnd = content.find('"', keyStart + 1);
        if (keyEnd == std::string::npos) break;

        size_t colon = content.find(':', keyEnd + 1);
        if (colon == std::string::npos) break;

        size_t valStart = content.find('"', colon + 1);
        if (valStart == std::string::npos) break;
        size_t valEnd = content.find('"', valStart + 1);
        if (valEnd == std::string::npos) break;

        std::string key = content.substr(keyStart + 1, keyEnd - keyStart - 1);
        std::string val = content.substr(valStart + 1, valEnd - valStart - 1);
        data_[key] = val;

        pos = valEnd + 1;
    }
}

void Config::save() {
    ensureDir();
    std::ofstream f(filePath_);
    if (!f.is_open()) return;

    f << "{\n";
    for (auto it = data_.begin(); it != data_.end(); ++it) {
        f << "  \"" << it->first << "\": \"" << it->second << "\"";
        if (std::next(it) != data_.end()) f << ",";
        f << "\n";
    }
    f << "}\n";
}

std::string Config::get(const std::string& key, const std::string& def) const {
    auto it = data_.find(key);
    return it != data_.end() ? it->second : def;
}

void Config::set(const std::string& key, const std::string& value) {
    data_[key] = value;
}

bool Config::proxyEnabled() const { return get("proxy_enabled") == "true"; }
std::string Config::proxyType() const { return get("proxy_type", "socks5"); }
std::string Config::proxyAddress() const { return get("proxy_address", "127.0.0.1:7890"); }
int Config::sniPort() const { return std::stoi(get("sni_port", "443")); }
std::string Config::sniListen() const { return get("sni_listen", "127.0.0.1"); }
