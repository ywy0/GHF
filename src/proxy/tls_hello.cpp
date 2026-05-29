#include "tls_hello.h"
#include <cstring>
#include <cstdio>

std::string parseSni(const std::vector<uint8_t>& data) {
    if (data.size() < 43) return {};

    // TLS Record: ContentType(1) + Version(2) + Length(2) + Payload
    if (data[0] != 0x16) return {}; // Not handshake

    // Record length
    size_t recLen = ((size_t)data[3] << 8) | data[4];
    if (data.size() < 5 + recLen) return {};

    size_t off = 5;

    // Handshake: Type(1) + Length(3)
    if (data[off] != 0x01) return {}; // Not ClientHello
    // Skip handshake length (3 bytes) + client version (2 bytes) + random (32 bytes)
    off += 3 + 2 + 32;

    // Session ID
    if (off >= data.size()) return {};
    uint8_t sidLen = data[off];
    off += 1 + sidLen;
    if (off + 2 > data.size()) return {};

    // Cipher suites
    size_t csLen = ((size_t)data[off] << 8) | data[off + 1];
    off += 2 + csLen;
    if (off + 1 > data.size()) return {};

    // Compression methods
    uint8_t cmLen = data[off];
    off += 1 + cmLen;
    if (off + 2 > data.size()) return {};

    // Extensions
    size_t extLen = ((size_t)data[off] << 8) | data[off + 1];
    off += 2;
    if (off + extLen > data.size()) return {};

    size_t extEnd = off + extLen;
    while (off + 4 <= extEnd) {
        uint16_t extType = ((uint16_t)data[off] << 8) | data[off + 1];
        size_t elen = ((size_t)data[off + 2] << 8) | data[off + 3];
        off += 4;

        if (off + elen > extEnd) break;

        if (extType == 0x0000 && elen >= 5) {
            // SNI extension: server_name_list_length(2) + server_name_type(1) + hostname_len(2) + hostname
            if (data[off + 2] == 0x00) { // type == hostname
                size_t hnLen = ((size_t)data[off + 3] << 8) | data[off + 4];
                if (off + 5 + hnLen <= extEnd) {
                    return std::string((const char*)&data[off + 5], hnLen);
                }
            }
            break;
        }

        off += elen;
    }

    return {};
}
