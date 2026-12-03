#include "BackendRpc.h"

#include <iostream>
#include <string>

int main(int argc, char* argv[]) {
    std::ios::sync_with_stdio(false);
    std::cin.tie(nullptr);

    std::string dataDir = "./traverse_data";
    for (int i = 1; i + 1 < argc; ++i) {
        if (std::string(argv[i]) == "--data-dir") {
            dataDir = argv[i + 1];
        }
    }

    std::string line;
    while (std::getline(std::cin, line)) {
        if (line.empty()) continue;
        std::string resp = traverse::handleBackendRequest(line, dataDir);
        std::cout << resp << '\n' << std::flush;
    }
    return 0;
}
