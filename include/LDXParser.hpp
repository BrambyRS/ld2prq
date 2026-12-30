#pragma once
#include <vector>

/**
 * @brief Structure to hold content from LDX files.
 *
 * Contains the number of laps and the lap times for each lap (as an
 * integer number of milliseconds).
 */
struct LDXContent {
    unsigned int n_laps;
    std::vector<unsigned int> lap_times;
};

/**
 * @brief Parses an LDX file and returns its content as an LDXContent structure.
 *
 * @param filename The path to the LDX file to parse.
 * @return An LDXContent structure containing the parsed data.
 */
LDXContent parse_ldx(const std::string& file_name);