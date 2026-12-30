#pragma once

#include <cstdint>
#include <string>
#include <vector>

/**
 * @brief Structure to hold content from LDX files.
 *
 * Contains the number of laps and the lap times for each lap (as an
 * integer number of microseconds).
 */
struct LDXContent {
    uint64_t n_laps;
    std::vector<uint64_t> lap_times;
};

/**
 * @brief Parses an LDX file and returns its content as an LDXContent structure.
 *
 * @param filename The path to the LDX file to parse.
 * @return An LDXContent structure containing the parsed data.
 */
LDXContent parse_ldx(const std::string& file_name);
