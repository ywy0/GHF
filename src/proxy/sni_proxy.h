#pragma once
#include <string>
#include <winsock2.h>

class SniProxy {
public:
    SniProxy(const std::string& listenAddr, int port);
    ~SniProxy();

    void run();
    void stop();

    static void startBackground(const std::string& listenAddr, int port);
    static void stopBackground();
    static bool isRunning();
    static int  getPid();

    static std::string pidFilePath();

private:
    SOCKET listenSocket_;
    std::string listenAddr_;
    int port_;
    volatile bool running_;
};
