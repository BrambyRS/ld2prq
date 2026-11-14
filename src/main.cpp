#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <string>

#include "LDParser.hpp"

/**
 * @brief Replaces any character that is not alphanumeric, a hyphen, or an
 *        underscore with an underscore, making a string safe for use in a filename.
 */
static std::string to_safe_filename(std::string s) {
    for (char& c : s)
        if (!std::isalnum(static_cast<unsigned char>(c)) && c != '-' && c != '_')
            c = '_';
    return s;
}

int main(int argc, const char** argv) {
    std::string ld_path;
    if (argc > 1) {
        ld_path = argv[1];
        if (!std::filesystem::exists(ld_path)) {
            std::cerr << "Path does not exist: " << ld_path << std::endl;
            return 1;
        }
    } else {
        std::cerr << "Missing argument for ld_path" << std::endl;
        return 1;
    }

    std::ifstream ld_file(ld_path, std::ios::binary);
    if (!ld_file.is_open()) {
        std::cerr << "Failed to open file: " << ld_path << std::endl;
        return 1;
    }

    LDHeader header(ld_file);

    std::cout << "Driver:    " << header.driver << "\n"
              << "Vehicle:   " << header.vehicle_id << "\n"
              << "Venue:     " << header.venue << "\n"
              << "Event:     " << header.event << "\n"
              << "Session:   " << header.session << "\n"
              << "Date/Time: " << header.date << " " << header.time << "\n"
              << "Channels:  " << header.num_channs << "\n\n";

    auto channels = readChannels(ld_file, header.channel_md_offset, header.channel_data_offset);

    const std::filesystem::path out_dir = std::filesystem::path(ld_path).parent_path();
    const std::string ld_stem = std::filesystem::path(ld_path).stem().string();

    for (const auto& chan : channels) {
        std::vector<double> samples;
        try {
            samples = chan.readSamples(ld_file);
        } catch (const std::exception& e) {
            std::cerr << "Skipping channel '" << chan.name << "': " << e.what() << "\n";
            continue;
        }

        const std::filesystem::path csv_path =
            out_dir / (ld_stem + "_" + to_safe_filename(chan.name) + ".csv");

        std::ofstream csv(csv_path);
        if (!csv) {
            std::cerr << "Failed to create: " << csv_path << "\n";
            continue;
        }

        // Header row: time column, then channel name with unit in parentheses.
        csv << "time_s,";
        if (chan.unit.empty())
            csv << chan.name;
        else
            csv << chan.name << " (" << chan.unit << ")";
        csv << "\n";

        // Data rows: timestamp derived from sample index and recording frequency.
        csv << std::setprecision(10);
        const double dt = chan.freq > 0 ? 1.0 / chan.freq : 0.0;
        for (std::size_t i = 0; i < samples.size(); ++i)
            csv << (static_cast<double>(i) * dt) << "," << samples[i] << "\n";

        std::cout << "  [" << chan.freq << " Hz, " << samples.size() << " samples] " << chan.name
                  << " → " << csv_path.filename().string() << "\n";
    }

    return 0;
}
