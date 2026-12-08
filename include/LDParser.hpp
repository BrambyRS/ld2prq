#pragma once

#include <cstdint>
#include <fstream>
#include <string>
#include <vector>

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
     * populates all member fields. The channel count is extracted from the low 16 bits of the
     * packed @c num_channs field (stored on disk as @c (n << 16) | n).
     *
     * @param file  An open binary input stream positioned at the start of the LD file.
     * @throws std::runtime_error if the stream contains fewer bytes than the header requires.
     */
    LDHeader(std::ifstream& file);
    ~LDHeader();
};

/**
 * @brief Data type of raw channel samples as stored in the LD file.
 *
 * The on-disk type is encoded across two fields (@c dtype_a and @c dtype) in the
 * channel metadata block. This enum represents the decoded result.
 */
enum class SampleType {
    Unknown, ///< Unrecognised @c dtype_a / @c dtype combination; channel should be skipped.
    Float16, ///< IEEE 754 half-precision float (dtype_a=0x07, dtype=2; 2 bytes per sample).
    Float32, ///< IEEE 754 single-precision float (dtype_a=0x07, dtype=4; 4 bytes per sample).
    Float64, ///< IEEE 754 double-precision float (dtype_a=0x08, dtype=0x08; 8 bytes per sample).
    Int16,   ///< Signed 16-bit integer (dtype_a=0x00/0x03/0x05, dtype=2; 2 bytes per sample).
    Int32,   ///< Signed 32-bit integer (dtype_a=0x00/0x03/0x05/0x06, dtype=4; 4 bytes per sample).
};

/**
 * @brief Parsed metadata for a single channel in a MoTeC LD file.
 *
 * Channel metadata blocks form a doubly-linked list in the file; each block holds
 * navigation pointers, data-type information, scaling coefficients, and descriptive
 * strings. The raw sample data is stored separately and is read on demand via
 * @c readSamples().
 *
 * @note Scaling is applied by the caller, not by @c readSamples(). Float
 *       channels are already in physical units. Integer channels use:
 *       @c physical = raw * mul / (scale × 10^dec_exp) + shift
 *
 * @see readChannels()
 */
class LDChannel {
public:
    uint32_t next_meta_ptr; ///< File offset to the next channel metadata block; 0 if last.
    uint32_t data_ptr;      ///< File offset to the raw sample data for this channel.
    uint32_t data_len;      ///< Number of samples stored for this channel.
    uint16_t freq;          ///< Recording frequency in Hz.
    int16_t shift;          ///< Scaling shift: physical = raw * mul / (scale × 10^dec_exp) + shift.
    int16_t mul;            ///< Scaling multiplier.
    int16_t scale;          ///< Scaling divisor.
    int16_t dec_exp;        ///< Decimal exponent (4th int16 in metadata block); effective divisor is scale × 10^dec_exp.
    uint16_t dtype_a;       ///< Raw primary type discriminator read from the metadata block.
    uint16_t dtype;         ///< Raw secondary type discriminator read from the metadata block.
    std::string name;       ///< Channel name (max 31 characters).
    std::string short_name; ///< Short channel name (max 7 characters).
    std::string unit;       ///< Physical unit string (max 7 characters), e.g. "rpm", "km/h".
    SampleType sample_type; ///< Decoded data type of the raw sample values.

    /**
     * @brief Constructs an LDChannel by reading one metadata block from @p file.
     *
     * Seeks to @p meta_offset, reads exactly 124 bytes, and populates all member
     * fields. The sample type is decoded from the two on-disk type fields.
     *
     * @param file        An open binary input stream for the LD file.
     * @param meta_offset File offset of this channel's metadata block.
     * @throws std::runtime_error if the seek or read fails.
     */
    LDChannel(std::ifstream& file, uint32_t meta_offset);
    ~LDChannel();

    /**
     * @brief Reads and decodes the raw sample data for this channel.
     *
     * Seeks to @c data_ptr, reads @c data_len samples according to @c sample_type,
     * and returns them as @c double values. No shift/mul/scale is applied.
     *
     * @param file  An open binary input stream for the same LD file.
     * @return      Ordered vector of @c data_len decoded sample values.
     * @throws std::runtime_error if @c sample_type is @c Unknown or the read fails.
     */
    std::vector<double> readSamples(std::ifstream& file) const;
};

/**
 * @brief Reads all channel metadata blocks from an LD file by following the linked list.
 *
 * Starting at @p meta_offset, repeatedly constructs @c LDChannel objects and follows
 * @c next_meta_ptr until the pointer is zero or a blank sentinel block is encountered.
 * Channels with an unknown sample type, zero samples, and an empty name are skipped.
 *
 * @param file        An open binary input stream for the LD file.
 * @param meta_offset File offset of the first channel metadata block
 *                    (from @c LDHeader::channel_md_offset).
 * @param data_offset File offset of the first sample data block
 *                    (from @c LDHeader::channel_data_offset); used only as a sentinel bound.
 * @return  Ordered list of channels as they appear in the linked list.
 */
std::vector<LDChannel> readChannels(std::ifstream& file, uint32_t meta_offset,
                                    uint32_t data_offset);


/**
 * @brief Reads all event metadata blocks from an LD file by following the linked list.

 * Starting at @p offset, constructs a single @c LDEvent object.
 * @param file        An open binary input stream for the LD file.
 * @param offset      File offset of the first event metadata block
 *                    (from @c LDHeader::event_md_offset).
 * @return  Ordered list of events as they appear in the linked list.
 */
class LDEvent {
public:
    std::string name;       ///< Event name (max 63 characters).
    std::string session;    ///< Session name (max 63 characters).
    std::string comment;    ///< Free-text comment (max 1023 characters).
    uint32_t venue_ptr;     ///< File offset of the associated venue metadata block.

    LDEvent(std::ifstream& file, uint32_t offset);
    ~LDEvent();
};


/**
 * @brief Represents a venue in the LD file.
 * 
 * Starting at @p offset, constructs a single @c LDVenue object.
 * @param file        An open binary input stream for the LD file.
 * @param offset      File offset of the venue metadata block.
 * @return  Constructed @c LDVenue object.
 */
class LDVenue {
public:
    std::string name;       ///< Venue name (max 63 characters).
    uint32_t vehicle_ptr;   ///< File offset of the associated vehicle metadata block.

    LDVenue(std::ifstream& file, uint32_t offset);
    ~LDVenue();
};

/**
 * @brief Represents a vehicle in the LD file.
 * 
 * Starting at @p offset, constructs a single @c LDVehicle object.
 * @param file        An open binary input stream for the LD file.
 * @param offset      File offset of the vehicle metadata block.
 * @return  Constructed @c LDVehicle object.
 */
class LDVehicle {
public:
    std::string id;          ///< Vehicle ID (max 63 characters).
    uint32_t weight;         ///< Vehicle weight.
    std::string type;        ///< Vehicle type (max 63 characters).
    std::string comment;     ///< Free-text comment (max 1023 characters).

    LDVehicle(std::ifstream& file, uint32_t offset);
    ~LDVehicle();
};