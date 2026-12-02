#!/usr/bin/env python3
"""Build the BLD simulation lookup tables from the lab measurements.

The input is ``BLD_PWM-analog_function.csv`` (semicolon separated, decimal
commas).  The script:

* parses every measurement block,
* ignores the duplicate copy of MEASUREMENT 2 at the top of the file,
* can use a single selected measurement block (``--label``) instead of averaging,
* drops the bad sensor channel that saturates around 3 V,
* ignores the BLUE channel of the blue-LED sensor for the GREEN table,
* averages the remaining sensors at every PWM point (trimmed mean by default),
* prints the C arrays used by ``include/simulator.h`` and, with ``--write``,
  updates the generated block in that header and writes a clean lookup CSV.

The measured sensor output is 0..5 V.  The firmware converts it to the
0..3.3 V DAC domain at run time (see SIM_SENSOR_MAX_VOLTAGE and
SIM_DAC_MAX_VOLTAGE in simulator.h), so the generated tables stay in the
same unit as the measurement CSV.
"""

from __future__ import annotations

import argparse
import csv
import re
import statistics
import sys
from collections import defaultdict
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
DEFAULT_INPUT = ROOT / "BLD_PWM-analog_function.csv"
DEFAULT_HEADER = ROOT / "include" / "simulator.h"
DEFAULT_OUTPUT = ROOT / "BLD_PWM-analog_function_lookup.csv"

# Same points as the firmware lookup table.
PWM_POINTS = [
    1, 5, 10, 15, 20, 25, 30, 35, 40, 45,
    50, 55, 60, 65, 70, 75, 80, 85, 90, 91,
    95, 99,
]

# Sensor supply and DAC output range used by the test device.  Keep these in
# sync with SIM_SENSOR_MAX_VOLTAGE / SIM_DAC_MAX_VOLTAGE in simulator.h.
SENSOR_MAX_V = 5.0
DAC_MAX_V = 3.3
DAC_CALIBRATION = 0.976
DAC_MAX_CALIBRATED_V = DAC_MAX_V * DAC_CALIBRATION
SENSOR_TO_DAC_SCALE = DAC_MAX_CALIBRATED_V / SENSOR_MAX_V

MEDIA = (
    ("WATER", "water", "WATER"),
    ("BLOOD", "blood", "TESZT FOLIA"),
    ("AIR", "air", "AIR"),
)

LEDS = ("RED", "GREEN")

BEGIN_MARKER = "// BEGIN GENERATED LOOKUP TABLES"
END_MARKER = "// END GENERATED LOOKUP TABLES"


def cell(row, index):
    return row[index].strip() if index < len(row) and row[index] else ""


def number(text):
    """Parse a Hungarian decimal-comma number, returning None if not numeric."""
    text = text.strip().replace(" ", "").replace("\xa0", "").replace(",", ".")
    if not text:
        return None
    try:
        return float(text)
    except ValueError:
        return None


def is_pwm(text):
    value = number(text)
    return value is not None and 0 <= value <= 100 and abs(value - round(value)) < 1e-9


def media_key(name):
    name = name.lower()
    if "water" in name:
        return "WATER"
    if "air" in name:
        return "AIR"
    if "teszt" in name or "2.1" in name or "2ml" in name or "blood" in name:
        return "BLOOD"
    return None


def parse_blocks(rows):
    """Return all non-empty measurement blocks in the CSV."""
    blocks = []
    i = 0
    while i < len(rows):
        row = rows[i]
        if not row or not cell(row, 0).lower().startswith("tube filled with"):
            i += 1
            continue

        label = ""
        for j in range(i - 1, max(-1, i - 6), -1):
            candidate = cell(rows[j], 0)
            if candidate and candidate.lower() not in ("", "supply 5v"):
                label = candidate
                break

        media_row = row
        rg_row = rows[i + 1] if i + 1 < len(rows) else []

        groups = []
        for column in (1, 4, 7, 10):
            medium = cell(media_row, column)
            led_a = cell(rg_row, column) or "RED"
            led_b = cell(rg_row, column + 1) or "GREEN"
            groups.append({
                "column": column,
                "medium": medium,
                "led_a": led_a,
                "led_b": led_b,
            })

        data = []
        k = i + 3  # skip "tube filled", "R/G control" and "PWM control" rows
        while k < len(rows):
            measurement = rows[k]
            first = cell(measurement, 0)
            if not first or not is_pwm(first):
                break

            pwm = int(round(number(first)))
            values = {}
            for group in groups:
                column = group["column"]
                values[(column, group["led_a"])] = number(cell(measurement, column))
                values[(column, group["led_b"])] = number(cell(measurement, column + 1))

            if any(value is not None for value in values.values()):
                data.append((pwm, values))
            k += 1

        if data:
            blocks.append({
                "label": label,
                "groups": groups,
                "data": data,
                "line": i + 1,
            })
        i = k

    return blocks


def block_signature(block):
    """Signature of the useful channels, used to remove copied blocks.

    The first WATER pair (column 1) is deliberately ignored: in the leading
    block it contains the bad 3 V-saturating sensor, while the duplicate
    MEASUREMENT 2 has a typo in one of those cells.
    """
    signature = []
    for pwm, values in block["data"]:
        row = []
        for (column, led), value in sorted(values.items()):
            if column not in (4, 7, 10):
                continue
            row.append((column, led, None if value is None else round(value, 2)))
        signature.append((pwm, tuple(row)))
    return tuple(signature)


def deduplicate(blocks):
    unique = []
    seen = {}
    for block in blocks:
        signature = block_signature(block)
        if signature not in seen:
            seen[signature] = block
            unique.append(block)
            continue

        previous = seen[signature]
        # Prefer the explicitly numbered measurement over the unnamed copy.
        if block["label"].upper().startswith("MEASUREMENT") and not \
                previous["label"].upper().startswith("MEASUREMENT"):
            index = unique.index(previous)
            unique[index] = block
            seen[signature] = block
            print(f"  duplicate ignored: {previous['label']} (line {previous['line']})")
        else:
            print(f"  duplicate ignored: {block['label']} (line {block['line']})")
    return unique


def is_3v_saturating(series):
    """Detect the known bad channel: output rises towards ~3 V and clips."""
    points = [(pwm, value) for pwm, value in series if value is not None]
    if len(points) < 3:
        return False
    first = points[0][1]
    last = points[-1][1]
    maximum = max(value for _, value in points)
    return 2.4 <= maximum <= 3.3 and last > first + 0.2


def collect_samples(blocks):
    samples = defaultdict(list)
    sources = defaultdict(set)

    for block in blocks:
        for group in block["groups"]:
            medium = media_key(group["medium"])
            if medium is None:
                print(f"  warning: unknown medium '{group['medium']}' in {block['label']}")
                continue

            series = {
                led: [(pwm, values.get((group["column"], led))) for pwm, values in block["data"]]
                for led in (group["led_a"], group["led_b"])
            }

            if any(is_3v_saturating(values) for values in series.values()):
                print(
                    f"  bad 3 V-saturating channel excluded: "
                    f"{block['label']}, {group['medium']}, "
                    f"column {group['column']} ({group['led_a']}/{group['led_b']})"
                )
                continue

            for led in (group["led_a"], group["led_b"]):
                if led not in LEDS:
                    print(
                        f"  {led} channel ignored for the {LEDS[0]}/{LEDS[1]} table: "
                        f"{block['label']}, {group['medium']}"
                    )
                    continue

                for pwm, value in series[led]:
                    if value is not None:
                        samples[(medium, led, pwm)].append(value)
                        sources[(medium, led, pwm)].add(block["label"])

    return samples, sources


def aggregate(samples, method):
    tables = {}
    for medium, _, _ in MEDIA:
        for led in LEDS:
            values = []
            for pwm in PWM_POINTS:
                points = sorted(samples.get((medium, led, pwm), []))
                if not points:
                    raise SystemExit(f"missing data: {medium} {led} at {pwm}%")

                if method == "mean":
                    value = statistics.fmean(points)
                elif method == "median":
                    value = statistics.median(points)
                else:  # trimmed mean
                    trimmed = points[1:-1] if len(points) >= 5 else points
                    value = statistics.fmean(trimmed)
                values.append(value)
            tables[(medium, led)] = values
    return tables


def format_array(name, values):
    lines = [f"static const f32 {name}[SIM_NUM_ENTRIES] = {{"]
    for i in range(0, len(values), 10):
        chunk = ", ".join(f"{value:.2f}f" for value in values[i:i + 10])
        lines.append(f"    {chunk},")
    lines.append("};")
    return "\n".join(lines)


def generate_c_block(tables):
    parts = [
        "\n".join([
            "static const u8 sim_pwm_values[SIM_NUM_ENTRIES] = {",
            "    1, 5, 10, 15, 20, 25, 30, 35, 40, 45,",
            "    50, 55, 60, 65, 70, 75, 80, 85, 90, 91,",
            "    95, 99",
            "};",
        ])
    ]

    for medium, c_name, _ in MEDIA:
        for led in LEDS:
            parts.append(format_array(
                f"sim_sensor_{c_name}_{led.lower()}",
                tables[(medium, led)],
            ))
    return "\n\n".join(parts)


def update_header(header_path, c_block):
    text = header_path.read_text(encoding="utf-8")
    pattern = re.compile(
        re.escape(BEGIN_MARKER) + r".*?" + re.escape(END_MARKER),
        re.DOTALL,
    )
    if not pattern.search(text):
        raise SystemExit(
            f"markers not found in {header_path}; add:\n"
            f"{BEGIN_MARKER}\n{END_MARKER}"
        )
    replacement = f"{BEGIN_MARKER}\n{c_block}\n{END_MARKER}"
    header_path.write_text(pattern.sub(replacement, text, count=1), encoding="utf-8")


def write_lookup_csv(output_path, tables, label=None):
    header = ["PWM %"]
    for _, _, csv_name in MEDIA:
        for led in LEDS:
            header.append(f"{csv_name} {led} (sensor V)")
    for _, _, csv_name in MEDIA:
        for led in LEDS:
            header.append(f"{csv_name} {led} (DAC duty %)")

    lines = [
        "# Generated from BLD_PWM-analog_function.csv by tools/bld_lookup.py",
    ]
    if label:
        lines.append(f"# Selected measurement block: {label}")
        lines.append("# Values are the selected measurement; bad 3 V-saturating channel excluded.")
    else:
        lines.append("# Values are aggregated from good sensors; bad 3 V-saturating channel excluded.")
    lines.extend([
        f"# Conversion: sensor 0..{SENSOR_MAX_V:g} V -> DAC 0..{DAC_MAX_CALIBRATED_V:.4f} V "
        f"({SENSOR_TO_DAC_SCALE:.6f}); PWM duty 0..{DAC_CALIBRATION * 100.0:.1f} %.",
        ";".join(header),
    ])

    for index, pwm in enumerate(PWM_POINTS):
        row = [str(pwm)]
        sensor_values = {}
        for medium, _, _ in MEDIA:
            for led in LEDS:
                value = round(tables[(medium, led)][index], 2)
                sensor_values[(medium, led)] = value
                row.append(f"{value:.2f}".replace(".", ","))
        for medium, _, _ in MEDIA:
            for led in LEDS:
                sensor = min(sensor_values[(medium, led)], SENSOR_MAX_V)
                voltage = sensor * SENSOR_TO_DAC_SCALE
                duty = voltage / DAC_MAX_V * 100.0
                row.append(f"{min(duty, 100.0):.1f}".replace(".", ","))
        lines.append(";".join(row))

    output_path.write_text("\n".join(lines) + "\n", encoding="utf-8")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--input", type=Path, default=DEFAULT_INPUT)
    parser.add_argument("--header", type=Path, default=DEFAULT_HEADER)
    parser.add_argument("--output", type=Path, default=DEFAULT_OUTPUT)
    parser.add_argument("--label", default=None,
                        help="use only the measurement block with this label (e.g. 1578059)")
    parser.add_argument("--stat", choices=("trimmed", "mean", "median"), default="trimmed")
    parser.add_argument("--write", action="store_true", help="update simulator.h and write the lookup CSV")
    args = parser.parse_args()

    with args.input.open(encoding="utf-8-sig", newline="") as handle:
        rows = list(csv.reader(handle, delimiter=";"))

    print(f"Reading {args.input}")
    blocks = parse_blocks(rows)
    print(f"  {len(blocks)} non-empty measurement blocks")

    if args.label:
        available = sorted({block["label"] for block in blocks})
        selected = [block for block in blocks if block["label"] == args.label]
        if not selected:
            raise SystemExit(
                f"no block with label '{args.label}'; available: {', '.join(available)}"
            )
        blocks = selected
        print(f"  selected measurement block: {args.label}")

    print("Deduplicating copied blocks:")
    blocks = deduplicate(blocks)

    print("Collecting good sensor channels:")
    samples, sources = collect_samples(blocks)
    tables = aggregate(samples, args.stat)

    print(f"Aggregation: {args.stat}")
    for medium, _, _ in MEDIA:
        for led in LEDS:
            counts = [len(samples[(medium, led, pwm)]) for pwm in PWM_POINTS]
            print(f"  {medium:5s} {led:5s}: {min(counts)}..{max(counts)} sensors/point")

    c_block = generate_c_block(tables)
    print("\n" + c_block)

    if args.write:
        update_header(args.header, c_block)
        write_lookup_csv(args.output, tables, args.label)
        print(f"\nUpdated {args.header}")
        print(f"Wrote   {args.output}")


if __name__ == "__main__":
    main()
