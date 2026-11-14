#include <iostream>
#include <string>
#include <filesystem>

int main(int argc, const char** argv) {
    std::string ld_path;
    if (argc > 1) {
        ld_path = argv[1];
        // Check that the file path exists
        if (!std::filesystem::exists(ld_path)) {
            std::cerr << "Path does not exist: " << ld_path << std::endl;
            return 1;
        }
    } else {
        // Error if the file path is not provided
        std::cerr << "Missing argument for ld_path" << std::endl;
        return 1;
    }

    std::cout << "ld_path: " << ld_path << std::endl;
    return 0;
}