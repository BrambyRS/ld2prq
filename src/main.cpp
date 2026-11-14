#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

#include "LDParser.hpp"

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

    std::ifstream ld_file = std::ifstream(ld_path);
    if (!ld_file.is_open()) {
        std::cerr << "Failed to open file: " << ld_path << std::endl;
        ld_file.close();
        return 1;
    }

    // Process the header
    LDHeader header(ld_file);

    ld_file.close();

    std::cout << "Driver: " << header.driver << std::endl;
    std::cout << "Vehicle ID: " << header.vehicle_id << std::endl;
    std::cout << "Venue: " << header.venue << std::endl;
    std::cout << "Event: " << header.event << std::endl;
    std::cout << "Session: " << header.session << std::endl;
    std::cout << "Short Comment: " << header.short_comment << std::endl;
    std::cout << "Date: " << header.date << std::endl;
    std::cout << "Time: " << header.time << std::endl;
    return 0;
}