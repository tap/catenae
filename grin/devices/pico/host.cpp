// Copyright 2026 Timothy Place
#include <cstdio>

#include "device.h"

int main() {
    grin_board::device board{};
    for (;;) {
        const int c = std::getchar();
        if (c == EOF) {
            return std::ferror(stdin) ? 1 : 0;
        }
        const auto bytes = board.receive(static_cast<grin::byte>(c));
        if (bytes.size && (std::fwrite(bytes.data, 1, bytes.size, stdout) != bytes.size || std::fflush(stdout))) {
            return 2;
        }
    }
}
