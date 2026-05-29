CXX      = g++
CXXFLAGS = -std=c++17 -Wall -Wextra -O2
LDFLAGS  = -lwinhttp -lws2_32 -lshell32 -liphlpapi -lole32 -static-libstdc++ -static-libgcc

SRCS = src/main.cpp \
       src/utils/admin.cpp \
       src/utils/config.cpp \
       src/utils/doh_resolver.cpp \
       src/hosts/hosts_file.cpp \
       src/hosts/github_domains.cpp \
       src/proxy/tls_hello.cpp \
       src/proxy/tunnel.cpp \
       src/proxy/sni_proxy.cpp \
       src/gui/tray_app.cpp \
       src/mirror/mirror.cpp

OBJS = $(SRCS:.cpp=.o)
TARGET = ghf.exe

.PHONY: all clean

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CXX) $(OBJS) -o $(TARGET) $(LDFLAGS)

%.o: %.cpp
	$(CXX) $(CXXFLAGS) -c $< -o $@

clean:
	rm -f src/*.o src/**/*.o $(TARGET)
