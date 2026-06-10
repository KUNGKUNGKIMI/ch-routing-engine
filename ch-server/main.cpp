#include "server.h"

#include <iostream>
#include <string>

int main(int argc, char* argv[]) {
    std::string config_path = "../config.json";
    if (argc > 1) {
        config_path = argv[1];
    }

    try {
        ch_server::RouterServer server;
        server.Init(config_path);
        server.Start();
    } catch (const std::exception& e) {
        std::cerr << "Fatal: " << e.what() << '\n';
        return 1;
    }

    return 0;
}
