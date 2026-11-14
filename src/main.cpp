#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

#include <arrow/api.h>
#include <arrow/io/api.h>
#include <parquet/arrow/writer.h>

#include "LDParser.hpp"

static void ok(const arrow::Status& s) {
    if (!s.ok()) throw std::runtime_error("Arrow: " + s.ToString());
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
    auto props = parquet::WriterProperties::Builder()
                     .compression(parquet::Compression::SNAPPY)
                     ->build();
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

    // ── Read all samples ────────────────────────────────────────────────────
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

    // ── Build .prq (continuous channel data) ───────────────────────────────
    // All channels are resampled to a common time axis at max_freq using
    // zero-order hold (each sample repeated for the duration it was current).
    std::vector<std::shared_ptr<arrow::Field>> fields;
    std::vector<std::shared_ptr<arrow::Array>> arrays;

    {
        const double dt = 1.0 / max_freq;
        std::vector<double> t(max_rows);
        for (uint64_t i = 0; i < max_rows; ++i) t[i] = i * dt;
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
        const double scale_div = is_int
            ? (cd.meta->scale != 0 ? static_cast<double>(cd.meta->scale) : 1.0)
              * std::pow(10.0, static_cast<double>(cd.meta->dec_exp))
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
                  << "  shift=" << cd.meta->shift
                  << "  mul=" << cd.meta->mul
                  << "  scale=" << cd.meta->scale
                  << "  dec_exp=" << cd.meta->dec_exp << "] "
                  << cd.meta->name << " (" << cd.meta->unit << ")\n";
    }

    const auto prq_path = out_dir / (ld_stem + ".prq");
    write_parquet(arrow::Table::Make(arrow::schema(fields), arrays), prq_path);
    std::cout << "\nWrote " << prq_path.filename().string()
              << "  (" << max_rows << " rows × " << arrays.size() << " cols)\n";

    // ── Build .prqm (session metadata) ─────────────────────────────────────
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
    write_parquet(
        arrow::Table::Make(
            arrow::schema({
                arrow::field("driver", arrow::utf8()),
                arrow::field("vehicle_id", arrow::utf8()),
                arrow::field("venue", arrow::utf8()),
                arrow::field("event", arrow::utf8()),
                arrow::field("session", arrow::utf8()),
                arrow::field("short_comment", arrow::utf8()),
                arrow::field("date", arrow::utf8()),
                arrow::field("time", arrow::utf8()),
                arrow::field("num_channels", arrow::int32()),
            }),
            {
                str_arr(header.driver),
                str_arr(header.vehicle_id),
                str_arr(header.venue),
                str_arr(header.event),
                str_arr(header.session),
                str_arr(header.short_comment),
                str_arr(header.date),
                str_arr(header.time),
                int_arr(static_cast<int32_t>(loaded.size())),
            }),
        prqm_path);
    std::cout << "Wrote " << prqm_path.filename().string() << "\n";

    return 0;
}
