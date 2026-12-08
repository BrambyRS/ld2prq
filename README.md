# ld2prq

Converts MoTeC `.ld` data logger files to [Apache Parquet](https://parquet.apache.org/) format for use in Python, R, or any other analytics tooling. Based on the reverse engineering work of [gotzl/ldparser](https://github.com/gotzl/ldparser/tree/master).

## Output files

Running `ld2prq` on `<stem>.ld` produces two files next to the source file:

| File | Contents |
|------|----------|
| `<stem>.prq` | All continuous channel data — one `float64 time_s` column followed by one `float32` column per channel, all at the highest recorded frequency (lower-frequency channels are zero-order-hold upsampled). Channel physical units are stored as Arrow field metadata under the key `unit`. Uses Snappy compression. |
| `<stem>.prqm` | Session metadata as a pretty-printed JSON file. See [Metadata fields](#metadata-fields) below. |

### Metadata fields

| Key | Type | Source |
|-----|------|--------|
| `driver` | string | LD file header |
| `vehicle_id` | string | LD file header |
| `venue` | string | LD file header |
| `event` | string | LD file header |
| `session` | string | LD file header |
| `short_comment` | string | LD file header |
| `date` | string | LD file header |
| `time` | string | LD file header |
| `num_channels` | number | Derived |
| `event_metadata.name` | string | Event block |
| `event_metadata.session` | string | Event block |
| `event_metadata.comment` | string | Event block (long comment) |
| `venue_metadata.name` | string | Venue block |
| `vehicle_metadata.id` | string | Vehicle block |
| `vehicle_metadata.weight` | number | Vehicle block |
| `vehicle_metadata.type` | string | Vehicle block |
| `vehicle_metadata.comment` | string | Vehicle block |

## Usage

```
ld2prq <path/to/file.ld>
```

### Python quick-start

```python
import json
import pyarrow.parquet as pq
import pandas as pd

tbl  = pq.read_table("my_session.prq")
with open("my_session.prqm") as f:
    meta = json.load(f)

df = tbl.to_pandas()
print(df[["time_s", "Ground Speed", "Engine RPM"]].head())

# Channel units are stored in Arrow field metadata
units = {f.name: (f.metadata or {}).get(b"unit", b"").decode()
         for f in tbl.schema}

# Access event / venue / vehicle detail
print(meta["event_metadata"]["comment"])
print(meta["vehicle_metadata"]["type"], meta["vehicle_metadata"]["weight"])
```

## Dependencies

Requires [Apache Arrow](https://arrow.apache.org/) (≥ 20) with the Parquet component. On macOS:

```bash
brew install apache-arrow
```

No other external dependencies — [nlohmann/json](https://github.com/nlohmann/json) is vendored under `include/nlohmann/`, and the C++17 standard library covers everything else.

## Building

```bash
cmake -B build
cmake --build build
```

The CMake configuration automatically searches `/opt/homebrew` for the Arrow installation.

## Scaling formula

Integer channels (`Int16` / `Int32`) in MoTeC LD files store raw counts; the physical value is reconstructed as:

```
physical = raw × mul / (scale × 10^dec_exp) + shift
```

where `shift`, `mul`, `scale` are `int16` fields in the 124-byte channel metadata block, and `dec_exp` is the **fourth** `int16` immediately following them (at offset 30). This field was previously labelled `unknown` in existing parsers — the separate `dec` byte at offset 100 is always zero in practice and is not used.

Empirically validated against Assetto Corsa–generated files:

| Channel | Expected | Result |
|---------|----------|--------|
| Engine RPM | 3 000 – 13 050 rpm | 3 713 – 13 116 rpm ✓ |
| Ground Speed | 0 – 350 km/h | 7 – 287 km/h ✓ |
| Gear | 0 – 7 | 0 – 7 ✓ |
| Brake Pos | 0 – 100 % | 0 – 100 % ✓ |
| Tire Temp (core) | 50 – 150 °C | 69 – 98 °C ✓ |
| Longitudinal G | ± 5 g | −4.6 – 2.3 g ✓ |

Float channels (`Float16` / `Float32` / `Float64`) are already in physical units and are written as-is.

## Known limitations

- `.ldx` sidecar files (lap beacon timestamps) are not yet parsed; `total_laps`, `fastest_lap`, and `fastest_lap_time_ms` are not yet included in `.prqm`.
