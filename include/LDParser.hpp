#pragma once

#include <cstdint>
#include <fstream>
#include <string>

/**
 * @brief Parsed representation of a MoTeC LD file header.
 *
 * Constructed by reading the first 1890 bytes of an LD file. The header contains
 * file-navigation pointers used to locate channel metadata and data blocks, as well
 * as session descriptors such as driver, vehicle, venue, event, and timestamp.
 *
 * All string fields are stripped of null padding. Date and time are stored as-is
 * from the file.
 *
 * @note The file stream passed to the constructor must be opened in binary mode
 *       (@c std::ios::binary) to avoid newline translation on Windows.
 *
 * @see LDHeader(std::ifstream&)
 */
class LDHeader {
public:
    uint32_t channel_md_offset;   ///< File offset (bytes) to the channel metadata block.
    uint32_t channel_data_offset; ///< File offset (bytes) to the channel data block.
    uint32_t event_offset;        ///< File offset (bytes) to the event/aux block; 0 if absent.
    uint32_t num_channs;          ///< Number of channels recorded in the file.
    std::string driver;           ///< Driver name (max 63 characters).
    std::string vehicle_id;       ///< Vehicle identifier (max 63 characters).
    std::string venue;            ///< Venue name (max 63 characters).
    std::string event;            ///< Event name (max 63 characters).
    std::string session;          ///< Session name (max 63 characters).
    std::string short_comment;    ///< Short free-text comment (max 63 characters).
    std::string date;             ///< Session date in "DD/MM/YYYY" format.
    std::string time;             ///< Session time in "HH:MM:SS" or "HH:MM" format.

    /**
     * @brief Constructs an LDHeader by reading from the given file stream.
     *
     * Reads exactly 1890 bytes starting at the current stream position and
     * populates all member fields. The stream position is advanced past the header
     * on success.
     *
     * @param file  An open binary input stream positioned at the start of the LD file.
     * @throws std::runtime_error if the stream contains fewer bytes than the header requires.
     */
    LDHeader(std::ifstream& file);
    ~LDHeader();
};