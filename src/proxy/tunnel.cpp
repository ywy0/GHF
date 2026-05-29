#include "tunnel.h"
#include <vector>
#include <algorithm>

void tunnel(SOCKET a, SOCKET b) {
    std::vector<char> buf(65536);

    while (true) {
        fd_set rset;
        FD_ZERO(&rset);
        FD_SET(a, &rset);
        FD_SET(b, &rset);

        SOCKET maxfd = std::max(a, b);
        if (select((int)maxfd + 1, &rset, nullptr, nullptr, nullptr) <= 0) break;

        auto doForward = [&](SOCKET from, SOCKET to) {
            int n = recv(from, buf.data(), (int)buf.size(), 0);
            if (n <= 0) return false;

            // Send all bytes
            int sent = 0;
            while (sent < n) {
                int r = send(to, buf.data() + sent, n - sent, 0);
                if (r <= 0) return false;
                sent += r;
            }
            return true;
        };

        if (FD_ISSET(a, &rset) && !doForward(a, b)) break;
        if (FD_ISSET(b, &rset) && !doForward(b, a)) break;
    }
}
