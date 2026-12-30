#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>
#include <arrow/api.h>
#include <arrow/io/api.h>
#include <parquet/arrow/writer.h>

#include "LDParser.hpp"
#include "LDXParser.hpp"

static void ok(const arrow::Status& s) {
    if (!s.ok())
        throw std::runtime_error("Arrow: " + s.ToString());
}

template <typename BuilderT>
static std::shared_ptr<arrow::Array> finish(BuilderT& b) {
    std::shared_ptr<arrow::Array> arr;
    ok(b.Finish(&arr));
    return arr;
}

static void write_parquet(const std::shared_ptr<arrow::Table>& table,
                          const std::filesystem::path& path) {
    auto out = arrow::io::FileOutputStream::Open(path.string()).ValueOrDie();
    auto props =
        parquet::WriterProperties::Builder().compression(parquet::Compression::SNAPPY)->build();
    ok(parquet::arrow::WriteTable(*table, arrow::default_memory_pool(), out, 1 << 20, props));
}

int main(int argc, const char** argv) {
    std::string ld_path;
    if (argc > 1) {
        ld_path = argv[1];
        if (!std::filesystem::exists(ld_path)) {
            std::cerr << "Path does not exist: " << ld_path << "\n";
            return 1;
        }
    } else {
        std::cerr << "Usage: ld2prq <file.ld>\n";
        return 1;
    }

    // Check for the associated ldx file
    const std::filesystem::path ldx_path = std::filesystem::path(ld_path).replace_extension(".ldx");
    if (!std::filesystem::exists(ldx_path)) {
        std::cerr << "Associated LDX file does not exist: " << ldx_path << "\n";
        return 1;
    }

    std::ifstream ld_file(ld_path, std::ios::binary);
    if (!ld_file.is_open()) {
        std::cerr << "Failed to open: " << ld_path << "\n";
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

    // ── Read all samples ─────────────────────────────────────────────────────
    struct ChanData {
        const LDChannel* meta;
        std::vector<double> samples;
    };
    std::vector<ChanData> loaded;

    uint64_t max_rows = 0;
    uint16_t max_freq = 1;

    for (const auto& chan : channels) {
        try {
            auto samples = chan.readSamples(ld_file);
            if (samples.size() > max_rows) {
                max_rows = samples.size();
                max_freq = chan.freq > 0 ? chan.freq : 1;
            }
            loaded.push_back({&chan, std::move(samples)});
        } catch (const std::exception& e) {
            std::cerr << "Skipping channel '" << chan.name << "': " << e.what() << "\n";
        }
    }

    if (loaded.empty()) {
        std::cerr << "No channels could be read.\n";
        return 1;
    }

    // ── Read event, venue, and vehicle metadata ──────────────────────────────

    LDEvent event(ld_file, header.event_offset);
    LDVenue venue(ld_file, event.venue_ptr);
    LDVehicle vehicle(ld_file, venue.vehicle_ptr);

    // Read LDX content
    LDXContent ldx_content;
    try {
        ldx_content = parse_ldx(ldx_path);
    } catch (const std::exception& e) {
        std::cerr << "Error parsing LDX file: " << e.what() << "\n";
        return 1;
    }

    // ── Build .prq (continuous channel data) ─────────────────────────────────
    // All channels are resampled to a common time axis at max_freq using
    // zero-order hold (each sample repeated for the duration it was current).
    std::vector<std::shared_ptr<arrow::Field>> fields;
    std::vector<std::shared_ptr<arrow::Array>> arrays;

    {
        const double dt = 1.0 / max_freq;
        std::vector<double> t(max_rows);
        for (uint64_t i = 0; i < max_rows; ++i)
            t[i] = i * dt;
        arrow::DoubleBuilder b;
        ok(b.AppendValues(t));
        fields.push_back(arrow::field("time_s", arrow::float64(), /*nullable=*/false));
        arrays.push_back(finish(b));
    }

    for (const auto& cd : loaded) {
        const uint64_t n = cd.samples.size();
        const uint16_t freq = cd.meta->freq > 0 ? cd.meta->freq : 1;

        // Integer channels store raw counts; convert to physical units.
        // Formula: physical = raw * mul / (scale * 10^dec_exp) + shift
        // dec_exp is the 4th int16 in the metadata block (offset 30), NOT the dec byte
        // at offset 100 (which is always 0). Float channels are already in physical units.
        const bool is_int = (cd.meta->sample_type == SampleType::Int16 ||
                             cd.meta->sample_type == SampleType::Int32);
        const double scale_mul = is_int ? static_cast<double>(cd.meta->mul) : 1.0;
        const double scale_div =
            is_int ? (cd.meta->scale != 0 ? static_cast<double>(cd.meta->scale) : 1.0) *
                         std::pow(10.0, static_cast<double>(cd.meta->dec_exp))
                   : 1.0;
        const double scale_shift = is_int ? static_cast<double>(cd.meta->shift) : 0.0;

        std::vector<float> col(max_rows);
        for (uint64_t i = 0; i < max_rows; ++i) {
            const uint64_t src = std::min(i * freq / max_freq, n - 1);
            col[i] = static_cast<float>(cd.samples[src] * scale_mul / scale_div + scale_shift);
        }

        arrow::FloatBuilder b;
        ok(b.AppendValues(col));

        auto fmeta = arrow::key_value_metadata({"unit"}, {cd.meta->unit});
        fields.push_back(arrow::field(cd.meta->name, arrow::float32(), /*nullable=*/false, fmeta));
        arrays.push_back(finish(b));

        std::cout << "  [" << cd.meta->freq << " Hz, " << n << " samples"
                  << "  shift=" << cd.meta->shift << "  mul=" << cd.meta->mul
                  << "  scale=" << cd.meta->scale << "  dec_exp=" << cd.meta->dec_exp << "] "
                  << cd.meta->name << " (" << cd.meta->unit << ")\n";
    }

    const auto prq_path = out_dir / (ld_stem + ".prq");
    write_parquet(arrow::Table::Make(arrow::schema(fields), arrays), prq_path);
    std::cout << "\nWrote " << prq_path.filename().string() << "  (" << max_rows << " rows × "
              << arrays.size() << " cols)\n";

    // ── Build .prqm (session metadata json) ──────────────────────────────────

    nlohmann::json prqm;
    prqm["driver"] = header.driver;
    prqm["vehicle_id"] = header.vehicle_id;
    prqm["venue"] = header.venue;
    prqm["event"] = header.event;
    prqm["session"] = header.session;
    prqm["short_comment"] = header.short_comment;
    prqm["date"] = header.date;
    prqm["time"] = header.time;
    prqm["num_channels"] = static_cast<int32_t>(loaded.size());
    prqm["event_metadata"] = {
        {"name", event.name}, {"session", event.session}, {"comment", event.comment}};
    prqm["venue_metadata"] = {{"name", venue.name}};
    prqm["vehicle_metadata"] = {{"id", vehicle.id},
                                {"weight", vehicle.weight},
                                {"type", vehicle.type},
                                {"comment", vehicle.comment}};
    prqm["number_of_laps"] = static_cast<int32_t>(ldx_content.lap_times.size());
    prqm["lap_times"] = nlohmann::json(ldx_content.lap_times);

    auto str_arr = [](const std::string& val) -> std::shared_ptr<arrow::Array> {
        arrow::StringBuilder b;
        ok(b.Append(val));
        std::shared_ptr<arrow::Array> arr;
        ok(b.Finish(&arr));
        return arr;
    };
    auto int_arr = [](int32_t val) -> std::shared_ptr<arrow::Array> {
        arrow::Int32Builder b;
        ok(b.Append(val));
        std::shared_ptr<arrow::Array> arr;
        ok(b.Finish(&arr));
        return arr;
    };

    const auto prqm_path = out_dir / (ld_stem + ".prqm");
    std::ofstream(prqm_path) << prqm.dump(2);
    std::cout << "Wrote " << prqm_path.filename().string() << "\n";

    return 0;
}
