#pragma once
#include <string>
#include <map>

class Config {
public:
    static Config& instance();
    void load();
    void save();

    std::string get(const std::string& key, const std::string& def = "") const;
    void set(const std::string& key, const std::string& value);

    bool   proxyEnabled() const;
    std::string proxyType() const;
    std::string proxyAddress() const;
    int    sniPort() const;
    std::string sniListen() const;

private:
    Config() = default;
    std::map<std::string, std::string> data_;
    std::string filePath_;
    void ensureDir();
};
