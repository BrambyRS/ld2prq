#include "LDParser.hpp"

#include <cstring>
#include <stdexcept>

namespace {

/**
 * @brief Raw binary layout of the LD file header.
 *
 * Mirrors the on-disk structure exactly (little-endian, 1890 bytes).
 * Unknown and reserved regions are represented as padding byte arrays so that
 * a single @c file.read() call fills the entire header without manual seeking.
 *
 * Field offsets (hex):
 * @verbatim
 * 0x000  ldmarker          0x008  chann_meta_ptr    0x00C  chann_data_ptr
 * 0x024  event_ptr         0x040  _unk0[3]          0x046  device_serial
 * 0x04A  device_type       0x052  device_version    0x056  num_channs
 * 0x05E  date              0x07E  time_str          0x09E  driver
 * 0x0DE  vehicleid         0x15E  venue             0x5DE  pro_logging
 * 0x624  short_comment     0x6E2  event             0x722  session
 * @endverbatim
 */
#pragma pack(push, 1)
struct LDHeaderRaw {
    uint32_t ldmarker; ///< Magic number; always 0x40.
    uint8_t _pad0[4];
    uint32_t chann_meta_ptr; ///< File offset to the channel metadata block.
    uint32_t chann_data_ptr; ///< File offset to the channel data block.
    uint8_t _pad1[20];
    uint32_t event_ptr; ///< File offset to the event/aux block; 0 if absent.
    uint8_t _pad2[24];
    uint16_t _unk0[3];       ///< Unknown static values (device capability flags?).
    uint32_t device_serial;  ///< Logger device serial number.
    char device_type[8];     ///< Logger device type string (e.g. "M1").
    uint16_t device_version; ///< Logger firmware version.
    uint16_t _unk1;          ///< Unknown static value.
    uint32_t num_channs;     ///< Channel count packed as @c (n << 16) | n.
    uint8_t _pad3[4];
    char date[16]; ///< Session date string: "DD/MM/YYYY".
    uint8_t _pad4[16];
    char time_str[16]; ///< Session time string: "HH:MM:SS" or "HH:MM".
    uint8_t _pad5[16];
    char driver[64];    ///< Driver name.
    char vehicleid[64]; ///< Vehicle identifier.
    uint8_t _pad6[64];
    char venue[64]; ///< Venue name.
    uint8_t _pad7[64];
    uint8_t _pad8[1024];
    uint32_t pro_logging; ///< Pro-logging enable flag; magic value 0x06344004.
    uint8_t _pad9[66];
    char short_comment[64]; ///< Short free-text comment.
    uint8_t _pad10[126];
    char event[64];   ///< Event name.
    char session[64]; ///< Session name.
};
#pragma pack(pop)

static_assert(sizeof(LDHeaderRaw) == 1890, "LDHeaderRaw size mismatch");

/**
 * @brief Converts a fixed-length Latin-1 buffer to a UTF-8 @c std::string.
 *
 * MoTeC LD files encode strings in Windows-1252 / Latin-1. ASCII bytes (< 0x80)
 * pass through unchanged; bytes ≥ 0x80 are expanded to their two-byte UTF-8
 * representation so the result is valid UTF-8 on all platforms.
 *
 * @param buf  Pointer to the start of the fixed-size buffer.
 * @param len  Total capacity of the buffer in bytes.
 * @return     UTF-8 string up to the first null terminator.
 */
std::string latin1_to_utf8(const char* buf, std::size_t len) {
    std::string result;
    result.reserve(len);
    const char* end = buf + strnlen(buf, len);
    for (const char* p = buf; p != end; ++p) {
        const auto b = static_cast<unsigned char>(*p);
        if (b < 0x80) {
            result += static_cast<char>(b);
        } else {
            result += static_cast<char>(0xC0 | (b >> 6));
            result += static_cast<char>(0x80 | (b & 0x3F));
        }
    }
    return result;
}

} // namespace

/**
 * @brief Parses the LD file header from the current position of @p file.
 *
 * Reads exactly @c sizeof(LDHeaderRaw) bytes from @p file and populates all
 * member fields. The channel count is extracted from the low 16 bits of the
 * packed @c num_channs field (stored on disk as @c (n << 16) | n).
 *
 * @param file  An open input stream positioned at the start of the LD file.
 * @throws std::runtime_error if the read fails or the stream is too short.
 */
LDHeader::LDHeader(std::ifstream& file) {
    LDHeaderRaw raw{};
    if (!file.read(reinterpret_cast<char*>(&raw), sizeof(LDHeaderRaw)))
        throw std::runtime_error("Failed to read LD file header");

    channel_md_offset = raw.chann_meta_ptr;
    channel_data_offset = raw.chann_data_ptr;
    event_offset = raw.event_ptr;

    // The channel count is stored in both the low and high 16 bits.
    num_channs = raw.num_channs & 0xFFFF;

    date          = latin1_to_utf8(raw.date,          sizeof(raw.date));
    time          = latin1_to_utf8(raw.time_str,      sizeof(raw.time_str));
    driver        = latin1_to_utf8(raw.driver,        sizeof(raw.driver));
    vehicle_id    = latin1_to_utf8(raw.vehicleid,     sizeof(raw.vehicleid));
    venue         = latin1_to_utf8(raw.venue,         sizeof(raw.venue));
    short_comment = latin1_to_utf8(raw.short_comment, sizeof(raw.short_comment));
    event         = latin1_to_utf8(raw.event,         sizeof(raw.event));
    session       = latin1_to_utf8(raw.session,       sizeof(raw.session));
}

LDHeader::~LDHeader() = default;
