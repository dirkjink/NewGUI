#!/usr/bin/env python3
# Copyright 2026, The NewGUI Authors. All rights reserved.
# Distributed under the terms of the MIT License.
# SPDX-License-Identifier: MIT
"""Write the docs page of the CPU path's benchmarks (specification 24.12).

Reads the JSON of libngui/bench/ngui_bench (Google Benchmark, run with
--benchmark_repetitions and --benchmark_report_aggregates_only) and writes
a Markdown page with the medians per window size and scale, and those of
the clip fan-out per number of rectangles (specification 14.2, 24.7). The page is
GENERATED in the Docs workflow from the commit being deployed - never
checked in; mkdocs build --strict fails without it, which is the guard.

Usage: python3 .github/scripts/generate-benchmark-page.py <bench.json> [page.md]
"""

import json
import re
import sys
from pathlib import Path

COLUMNS = [
    ("Frame/Full", "Frame, alles neu"),
    ("Frame/Small", "Frame, ein Kontrollkästchen"),
    ("Raster/Skia", "Rastern Skia"),
    ("Raster/SkiaLinear", "Rastern Skia linear"),
    ("Raster/Blend2D", "Rastern Blend2D"),
    ("Present", "Übergeben"),
]
NAME_RE = re.compile(r"^(?P<kind>[A-Za-z0-9/]+)/(?P<width>\d+)x(?P<height>\d+)@(?P<scale>\d+)")
CLIP_RE = re.compile(r"^Clip/(?P<backend>[A-Za-z0-9]+)/(?P<count>\d+)")
CLIP_BACKENDS = [("Skia", "Skia (eine Region)"), ("Blend2D", "Blend2D (Fan-out)")]


def milliseconds(entry: dict) -> float:
    unit = entry["time_unit"]
    factor = {"s": 1000.0, "ms": 1.0, "us": 0.001, "ns": 0.000001}[unit]
    return entry["real_time"] * factor


def main() -> None:
    source = Path(sys.argv[1])
    output = Path(sys.argv[2] if len(sys.argv) > 2 else "docs/benchmarks/cpu-path.md")
    data = json.loads(source.read_text(encoding="utf-8"))
    medians: dict[tuple[int, int, int], dict[str, float]] = {}
    clips: dict[int, dict[str, float]] = {}
    for entry in data["benchmarks"]:
        if entry.get("aggregate_name", "median") != "median" or entry.get("error_occurred"):
            continue
        clip = CLIP_RE.match(entry["run_name"])
        if clip is not None:
            clips.setdefault(int(clip["count"]), {})[clip["backend"]] = milliseconds(entry)
            continue
        match = NAME_RE.match(entry["run_name"])
        if match is None:
            continue
        key = (int(match["width"]), int(match["height"]), int(match["scale"]))
        medians.setdefault(key, {})[match["kind"]] = milliseconds(entry)

    context = data["context"]
    lines = [
        "# Leistung des CPU-Pfads",
        "",
        "Was ein Frame auf der CPU kostet (Spezifikation 24.12), gemessen mit "
        "`libngui/bench/ngui_bench` (Google Benchmark) im Docs-Workflow für diesen Stand. "
        "Das Fenster hat ein Formular, eine Liste und einen Text und füllt die "
        "Fläche; die Größen sind Geräte-Pixel, bei Skalierung 2 ist das Fenster "  # codespell:ignore
        "logisch halb so groß. Mediane aus drei Wiederholungen, in Millisekunden "
        "je Frame.",
        "",
        "- **Frame, alles neu:** alle Views ungültig, bis der Frame übergeben ist "  # codespell:ignore
        "(Aufzeichnen, Rastern, Übergeben).",
        "- **Frame, ein Kontrollkästchen:** ein Kontrollkästchen umgeschaltet, bis "
        "der Frame übergeben ist.",  # codespell:ignore
        "- **Rastern:** die aufgezeichnete Liste des Fensters in eine Fläche gleicher "
        "Größe, je Backend; *linear* ist `gfx::Blending::Linear`.",  # codespell:ignore
        "- **Übergeben:** die Headless-Plattform übernimmt den ganzen Frame "
        "(eine Kopie aller Pixel).",
        "",
        "Geteilte CI-Rechner schwanken; die Werte zeigen Größenordnungen und "
        "Verhältnisse, keine Zusagen.",
        "",
        "| Geräte-Pixel | Skalierung | " + " | ".join(title for _, title in COLUMNS) + " |",
        "|---|---|" + "---:|" * len(COLUMNS),
    ]
    for (width, height, scale) in sorted(medians, key=lambda k: (k[0] * k[1], k[2])):
        row = medians[(width, height, scale)]
        cells = [f"{row[kind]:.2f}" if kind in row else "–" for kind, _ in COLUMNS]
        lines.append(f"| {width} × {height} | {scale} | " + " | ".join(cells) + " |")
    if clips:
        lines += [
            "",
            "## Clip aus vielen Rechtecken",
            "",
            "Was ein Clip aus *n* Rechtecken kostet (Spezifikation 14.2, offener "  # codespell:ignore
            "Punkt 24.7): eine Liste wie ein Fenster voller Controls (8 × 8 Zellen "
            "mit Verlauf, Rahmen, Linien, Ellipse und Beschriftung, 448 Operationen) "
            "auf 512 × 512 Pixeln, unter *n* waagerechten Streifen mit fast gleich vielen "  # codespell:ignore
            "Pixeln für jedes *n*. Skia clippt einmal auf die Region, Blend2D zeichnet "
            "jede Operation einmal je Rechteck. Millisekunden je Frame.",
            "",
            "| Rechtecke | " + " | ".join(title for _, title in CLIP_BACKENDS) + " |",
            "|---:|" + "---:|" * len(CLIP_BACKENDS),
        ]
        for count in sorted(clips):
            cells = [f"{clips[count][name]:.2f}" if name in clips[count] else "–"
                for name, _ in CLIP_BACKENDS]
            lines.append(f"| {count} | " + " | ".join(cells) + " |")
    lines += [
        "",
        f"Gemessen am {context['date'][:10]} auf {context['num_cpus']} CPUs zu "
        f"{context['mhz_per_cpu']} MHz, Google Benchmark {context.get('library_version', '?')}.",
        "",
    ]
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_text("\n".join(lines), encoding="utf-8")


if __name__ == "__main__":
    main()
