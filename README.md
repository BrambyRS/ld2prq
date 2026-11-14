# ld2prq

Converts MoTeC `.ld` data logger files to [Apache Parquet](https://parquet.apache.org/) format for use in Python, R, or any other analytics tooling. Based on the reverse engineering work of [gotzl/ldparser](https://github.com/gotzl/ldparser/tree/master).

## Output files

Running `ld2prq` on `<stem>.ld` produces two files next to the source file:

| File | Contents |
|------|----------|
| `<stem>.prq` | All continuous channel data — one `float64 time_s` column followed by one `float32` column per channel, all at the highest recorded frequency (lower-frequency channels are zero-order-hold upsampled). Channel physical units are stored as Arrow field metadata under the key `unit`. |
| `<stem>.prqm` | Session metadata — a single-row table with `driver`, `vehicle_id`, `venue`, `event`, `session`, `short_comment`, `date`, `time` (all `utf8`) and `num_channels` (`int32`). |

Both files use Snappy compression.

## Usage

```
ld2prq <path/to/file.ld>
```

### Python quick-start

```python
import pyarrow.parquet as pq
import pandas as pd

tbl  = pq.read_table("my_session.prq")
meta = pq.read_table("my_session.prqm").to_pydict()

df = tbl.to_pandas()
print(df[["time_s", "Ground Speed", "Engine RPM"]].head())

# Channel units are stored in Arrow field metadata
units = {f.name: (f.metadata or {}).get(b"unit", b"").decode()
         for f in tbl.schema}
```

## Dependencies

Requires [Apache Arrow](https://arrow.apache.org/) (≥ 20) with the Parquet component. On macOS:

```bash
brew install apache-arrow
```

No other external dependencies — the C++17 standard library covers everything else.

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

- The discrete event block (`.prqe`) is not yet implemented — the `event_offset` pointer in the header is parsed but the block is not read.
