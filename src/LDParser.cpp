#include "LDParser.hpp"

#include <cstring>
#include <sstream>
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
 * @brief Raw binary layout of one channel metadata block (little-endian, 124 bytes).
 *
 * Each block is a node in the channel doubly-linked list. @c next_meta_ptr chains
 * to the following block; a value of zero marks the end of the list.
 *
 * The sample data type is encoded across two fields:
 * @verbatim
 *   dtype_a       dtype  → SampleType
 *   0x07          2      → Float16
 *   0x07          4      → Float32
 *   0x06          any    → Int32
 *   0x00/0x03/0x05  2    → Int16
 *   0x00/0x03/0x05  4    → Int32
 *   0x08          0x08   → Float64
 * @endverbatim
 * The @c dtype field encodes the byte size of the sample (2 or 4); it is NOT
 * a 1-based index.
 */
#pragma pack(push, 1)
struct LDChannelRaw {
    uint32_t prev_meta_ptr; ///< File offset to the previous metadata block.
    uint32_t next_meta_ptr; ///< File offset to the next metadata block; 0 if last.
    uint32_t data_ptr;      ///< File offset to the raw sample data.
    uint32_t data_len;      ///< Number of samples.
    uint16_t _unk0;         ///< Unknown counter field.
    uint16_t dtype_a;       ///< Primary type discriminator (see table above).
    uint16_t dtype;         ///< Secondary type discriminator (see table above).
    uint16_t freq;          ///< Recording frequency in Hz.
    int16_t shift;          ///< Scaling addend.
    int16_t mul;            ///< Scaling multiplier.
    int16_t scale;          ///< Scaling divisor.
    int16_t _unk1;
    char name[32];          ///< Channel name.
    char unit[8];           ///< Physical unit string (e.g. "rpm").
    char short_name[8];     ///< Short channel name.
    char unit_tail[12];     ///< Unknown trailing unit bytes.
    float display_min;      ///< Display range minimum.
    float display_max;      ///< Display range maximum.
    uint8_t dec;            ///< Number of decimal places for display.
    uint8_t sample_mode;    ///< Sampling mode.
    uint8_t display_format; ///< Display format identifier.
    uint8_t _pad[13];
    uint32_t channel_md_ptr; ///< File offset to optional extended channel metadata.
    uint32_t extra_md_ptr;   ///< File offset to optional extra metadata.
};
#pragma pack(pop)

static_assert(sizeof(LDChannelRaw) == 124, "LDChannelRaw size mismatch");

/**
 * @brief Raw binary layout of the LD file event section.
 *
 * Mirrors the on-disk structure exactly (little-endian, 1156 bytes).
 * Unknown and reserved regions are represented as padding byte arrays so that
 * a single @c file.read() call fills the entire header without manual seeking.
 *
 * Field offsets (hex):
 * @verbatim
 * 0x000  name              0x040  session
 * 0x080  comment           0x0C0  venue_ptr
 * @endverbatim
 */
#pragma pack(push, 1)
struct LDEventRaw {
    char name[64];
    char session[64];
    char comment[1024];
    uint32_t venue_ptr;
};
#pragma pack(pop)

static_assert(sizeof(LDEventRaw) == 1156, "LDEvent size mismatch");

/**
 * @brief Raw binary layout of the LD file venue section.
 *
 * Mirrors the on-disk structure exactly (little-endian, 1102 bytes).
 * Unknown and reserved regions are represented as padding byte arrays so that
 * a single @c file.read() call fills the entire header without manual seeking.
 *
 * Field offsets (hex):
 * @verbatim
 * 0x000  name              0x040  unknown
 * 0x40A  vehicle_ptr
 * @endverbatim
 */
#pragma pack(push, 1)
struct LDVenueRaw {
    char name[64];
    char _pad[1034];
    uint32_t vehicle_ptr;
};
#pragma pack(pop)

static_assert(sizeof(LDVenueRaw) == 1102, "LDVenue size mismatch");

/**
 * @brief Raw binary layout of the LD file vehicle section.
 *
 * Mirrors the on-disk structure exactly (little-endian, 260 bytes).
 * Unknown and reserved regions are represented as padding byte arrays so that
 * a single @c file.read() call fills the entire header without manual seeking.
 *
 * Field offsets (hex):
 * @verbatim
 * 0x000  name              0x040  unknown           0x0C0  weight
 * 0x100  type              0x120  comment
 * @endverbatim
 */
#pragma pack(push, 1)
struct LDVehicleRaw {
    char id[64];
    char _pad[128];
    uint32_t weight;
    char type[32];
    char comment[32];
};
#pragma pack(pop)

static_assert(sizeof(LDVehicleRaw) == 260, "LDVehicle size mismatch");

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

/**
 * @brief Decodes the two on-disk type fields into a @c SampleType.
 *
 * @param dtype_a  Primary type discriminator from the channel metadata block.
 * @param dtype    Secondary type discriminator from the channel metadata block.
 * @return  The corresponding @c SampleType, or @c SampleType::Unknown if the
 *          combination is not recognised.
 */
SampleType decodeSampleType(uint16_t dtype_a, uint16_t dtype) {
    switch (dtype_a) {
    case 0x07:
        if (dtype == 2)
            return SampleType::Float16;
        if (dtype == 4)
            return SampleType::Float32;
        break;
    case 0x06:
        return SampleType::Int32;
    case 0x00:
    case 0x03:
    case 0x05:
        if (dtype == 2)
            return SampleType::Int16;
        if (dtype == 4)
            return SampleType::Int32;
        break;
    case 0x08:
        if (dtype == 0x08)
            return SampleType::Float64;
        break;
    }
    return SampleType::Unknown;
}

/**
 * @brief Converts an IEEE 754 half-precision value to @c float using bit manipulation.
 *
 * @param h  Raw 16-bit half-precision bits.
 * @return   The equivalent single-precision @c float.
 */
float float16_to_float32(uint16_t h) {
    const uint32_t sign = (h >> 15u) & 1u;
    const uint32_t exp = (h >> 10u) & 0x1Fu;
    const uint32_t mant = h & 0x3FFu;

    uint32_t bits;
    if (exp == 0) {
        // Zero or subnormal: map to a true zero (subnormals are rare in this context).
        bits = sign << 31u;
    } else if (exp == 31u) {
        // Infinity or NaN.
        bits = (sign << 31u) | 0x7F800000u | (mant << 13u);
    } else {
        // Normalised: re-bias the exponent from 15 to 127.
        bits = (sign << 31u) | ((exp + 127u - 15u) << 23u) | (mant << 13u);
    }

    float result;
    std::memcpy(&result, &bits, sizeof(result));
    return result;
}

/**
 * @brief Reads @p count raw values of type @p T from @p file and widens them to @c double.
 *
 * @tparam T  Arithmetic type matching the on-disk sample format.
 * @throws std::runtime_error if fewer than @p count samples can be read.
 */
template <typename T>
std::vector<double> read_typed(std::ifstream& file, uint32_t count) {
    std::vector<T> raw(count);
    if (!file.read(reinterpret_cast<char*>(raw.data()), count * sizeof(T)))
        throw std::runtime_error("Failed to read channel samples");
    return std::vector<double>(raw.begin(), raw.end());
}

} // namespace

// ─── LDHeader ────────────────────────────────────────────────────────────────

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

    date = latin1_to_utf8(raw.date, sizeof(raw.date));
    time = latin1_to_utf8(raw.time_str, sizeof(raw.time_str));
    driver = latin1_to_utf8(raw.driver, sizeof(raw.driver));
    vehicle_id = latin1_to_utf8(raw.vehicleid, sizeof(raw.vehicleid));
    venue = latin1_to_utf8(raw.venue, sizeof(raw.venue));
    short_comment = latin1_to_utf8(raw.short_comment, sizeof(raw.short_comment));
    event = latin1_to_utf8(raw.event, sizeof(raw.event));
    session = latin1_to_utf8(raw.session, sizeof(raw.session));
}

LDHeader::~LDHeader() = default;

// ─── LDChannel ───────────────────────────────────────────────────────────────

/**
 * @brief Constructs an LDChannel by seeking to @p meta_offset and reading 124 bytes.
 *
 * @param file        An open binary input stream for the LD file.
 * @param meta_offset File offset of this channel's metadata block.
 * @throws std::runtime_error if the seek or read fails.
 */
LDChannel::LDChannel(std::ifstream& file, uint32_t meta_offset) {
    file.seekg(meta_offset);
    LDChannelRaw raw{};
    if (!file.read(reinterpret_cast<char*>(&raw), sizeof(LDChannelRaw)))
        throw std::runtime_error("Failed to read channel metadata at offset " +
                                 std::to_string(meta_offset));

    next_meta_ptr = raw.next_meta_ptr;
    data_ptr = raw.data_ptr;
    data_len = raw.data_len;
    freq = raw.freq;
    shift = raw.shift;
    mul = raw.mul;
    scale = raw.scale;
    dec_exp = raw._unk1;  // 4th int16 after shift/mul/scale; this is the decimal exponent
    dtype_a = raw.dtype_a;
    dtype = raw.dtype;
    sample_type = decodeSampleType(raw.dtype_a, raw.dtype);

    name = latin1_to_utf8(raw.name, sizeof(raw.name));
    unit = latin1_to_utf8(raw.unit, sizeof(raw.unit));
    short_name = latin1_to_utf8(raw.short_name, sizeof(raw.short_name));
}

LDChannel::~LDChannel() = default;

/**
 * @brief Reads and decodes the raw sample data for this channel.
 *
 * Seeks to @c data_ptr and reads @c data_len samples according to @c sample_type,
 * widening each value to @c double. For @c Float16 samples the conversion from
 * half-precision to single-precision is performed via bit manipulation before
 * widening. No shift/mul/scale is applied.
 *
 * @param file  An open binary input stream for the same LD file.
 * @return      Ordered vector of @c data_len decoded sample values.
 * @throws std::runtime_error if @c sample_type is @c Unknown or the read fails.
 */
std::vector<double> LDChannel::readSamples(std::ifstream& file) const {
    if (sample_type == SampleType::Unknown) {
        std::ostringstream msg;
        msg << "Cannot read samples for channel '" << name << "': unknown sample type (dtype_a=0x"
            << std::hex << dtype_a << " dtype=0x" << dtype << std::dec << ")";
        throw std::runtime_error(msg.str());
    }

    file.seekg(data_ptr);

    if (sample_type == SampleType::Float16) {
        std::vector<uint16_t> raw(data_len);
        if (!file.read(reinterpret_cast<char*>(raw.data()), data_len * sizeof(uint16_t)))
            throw std::runtime_error("Failed to read float16 samples for channel '" + name + "'");
        std::vector<double> result(data_len);
        for (uint32_t i = 0; i < data_len; ++i)
            result[i] = static_cast<double>(float16_to_float32(raw[i]));
        return result;
    }

    switch (sample_type) {
    case SampleType::Float32:
        return read_typed<float>(file, data_len);
    case SampleType::Float64:
        return read_typed<double>(file, data_len);
    case SampleType::Int16:
        return read_typed<int16_t>(file, data_len);
    case SampleType::Int32:
        return read_typed<int32_t>(file, data_len);
    default:
        break; // unreachable: Unknown handled above
    }
    return {};
}

// ─── readChannels ────────────────────────────────────────────────────────────

/**
 * @brief Reads all channel metadata blocks by following the linked list.
 *
 * @param file        An open binary input stream for the LD file.
 * @param meta_offset File offset of the first channel metadata block.
 * @param data_offset File offset of the first sample data block (sentinel bound).
 * @return  Ordered list of channels as they appear in the linked list.
 */
std::vector<LDChannel> readChannels(std::ifstream& file, uint32_t meta_offset,
                                    uint32_t data_offset) {
    std::vector<LDChannel> channels;

    while (meta_offset != 0 && meta_offset < data_offset) {
        LDChannel chan(file, meta_offset);

        // A blank sentinel block signals the end of the list.
        if (chan.sample_type == SampleType::Unknown && chan.data_len == 0 && chan.name.empty())
            break;

        channels.push_back(chan);
        meta_offset = chan.next_meta_ptr;
    }

    return channels;
}

// ─── LD Event Information ────────────────────────────────────────────────────

LDEvent::LDEvent(std::ifstream& file, uint32_t offset) {
    file.seekg(offset);
    LDEventRaw raw;
    if(!file.read(reinterpret_cast<char*>(&raw), sizeof(LDEventRaw)))
        throw std::runtime_error("Failed to read LDEvent at offset " + std::to_string(offset));
    name = std::string(raw.name);
    session = std::string(raw.session);
    comment = std::string(raw.comment);
    venue_ptr = raw.venue_ptr;
}

LDEvent::~LDEvent() = default;

LDVenue::LDVenue(std::ifstream& file, uint32_t offset) {
    file.seekg(offset);
    LDVenueRaw raw;
    if(!file.read(reinterpret_cast<char*>(&raw), sizeof(LDVenueRaw)))
        throw std::runtime_error("Failed to read LDVenue at offset " + std::to_string(offset));
    name = std::string(raw.name);
    vehicle_ptr = raw.vehicle_ptr;
}
LDVenue::~LDVenue() = default;

LDVehicle::LDVehicle(std::ifstream& file, uint32_t offset) {
    file.seekg(offset);
    LDVehicleRaw raw;
    if(!file.read(reinterpret_cast<char*>(&raw), sizeof(LDVehicleRaw)))
        throw std::runtime_error("Failed to read LDVehicle at offset " + std::to_string(offset));
    id = std::string(raw.id);
    weight = raw.weight;
    type = std::string(raw.type);
    comment = std::string(raw.comment);
}
LDVehicle::~LDVehicle() = default;
