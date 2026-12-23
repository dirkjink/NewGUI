#!/usr/bin/env python3
# Copyright 2026, The NewGUI Authors. All rights reserved.
# Distributed under the terms of the MIT License.
# SPDX-License-Identifier: MIT
"""Write the docs page of the CPU path's benchmarks (specification 24.12).

Reads the JSON of ngui_bench/ngui-bench (Google Benchmark, run with
--benchmark_repetitions and --benchmark_report_aggregates_only) and writes
a Markdown page with the medians per window size and scale, those of
the clip fan-out per number of rectangles (specification 14.2, 24.7), and those
of a message that every view of a window hears (ADR-150). The page is
GENERATED in the Docs workflow from the commit being deployed - never
checked in; the --strict build of the site fails without it, which is the guard.

Usage: python3 .github/scripts/generate-benchmark-page.py <bench.json> [page.md]
"""

import json
import re
import sys
from pathlib import Path

COLUMNS = [
    ("Frame/Full", "Frame, all new"),
    ("Frame/Small", "Frame, one check box"),
    ("Raster/Skia", "Rasterize Skia"),
    ("Raster/SkiaLinear", "Rasterize Skia linear"),
    ("Raster/Blend2D", "Rasterize Blend2D"),
    ("Present", "Present"),
]
NAME_RE = re.compile(r"^(?P<kind>[A-Za-z0-9/]+)/(?P<width>\d+)x(?P<height>\d+)@(?P<scale>\d+)")
CLIP_RE = re.compile(r"^Clip/(?P<backend>[A-Za-z0-9]+)/(?P<count>\d+)")
CLIP_BACKENDS = [("Skia", "Skia (one region)"), ("Blend2D", "Blend2D (fan-out)")]
DISPATCH_RE = re.compile(r"^Dispatch/(?P<kind>[A-Za-z]+)/(?P<count>\d+)")
DISPATCH_KINDS = [("Activated", "Every view hears it"), ("Removing", "A view is taken out and back")]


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
    dispatches: dict[int, dict[str, float]] = {}
    for entry in data["benchmarks"]:
        if entry.get("aggregate_name", "median") != "median" or entry.get("error_occurred"):
            continue
        clip = CLIP_RE.match(entry["run_name"])
        if clip is not None:
            clips.setdefault(int(clip["count"]), {})[clip["backend"]] = milliseconds(entry)
            continue
        dispatch = DISPATCH_RE.match(entry["run_name"])
        if dispatch is not None:
            dispatches.setdefault(int(dispatch["count"]), {})[dispatch["kind"]] = (
                milliseconds(entry) * 1000.0)
            continue
        match = NAME_RE.match(entry["run_name"])
        if match is None:
            continue
        key = (int(match["width"]), int(match["height"]), int(match["scale"]))
        medians.setdefault(key, {})[match["kind"]] = milliseconds(entry)

    context = data["context"]
    lines = [
        "# CPU path performance",
        "",
        "What a frame costs on the CPU (specification 24.12), measured with "
        "`ngui_bench/ngui-bench` (Google Benchmark) in the Docs workflow for this commit. "
        "The window has a form, a list and a text and fills the area; the sizes "
        "are device pixels, at scale 2 the window is logically half as large. "
        "Medians of three repetitions, in milliseconds per frame.",
        "",
        "- **Frame, all new:** all views invalid, until the frame is presented "
        "(recording, rasterizing, presenting).",
        "- **Frame, one check box:** one check box toggled, until the frame is "
        "presented.",
        "- **Rasterize:** the window's recorded list into a surface of the same "
        "size, per backend; *linear* is `gfx::Blending::Linear`.",
        "- **Present:** the headless platform takes over the whole frame "
        "(a copy of all pixels).",
        "",
        "Shared CI machines vary; the values show orders of magnitude and "
        "ratios, no guarantees.",
        "",
        "| Device pixels | Scale | " + " | ".join(title for _, title in COLUMNS) + " |",
        "|---|---|" + "---:|" * len(COLUMNS),
    ]
    for (width, height, scale) in sorted(medians, key=lambda k: (k[0] * k[1], k[2])):
        row = medians[(width, height, scale)]
        cells = [f"{row[kind]:.2f}" if kind in row else "–" for kind, _ in COLUMNS]
        lines.append(f"| {width} × {height} | {scale} | " + " | ".join(cells) + " |")
    if clips:
        lines += [
            "",
            "## Clip of many rectangles",
            "",
            "What a clip of *n* rectangles costs (specification 14.2, open "
            "point 24.7): a list like a window full of controls (8 × 8 cells "
            "with gradient, frame, lines, ellipse and label, 448 operations) "
            "on 512 × 512 pixels, under *n* horizontal strips with almost the same number "
            "of pixels for every *n*. Skia clips once to the region, Blend2D draws "
            "each operation once per rectangle. Milliseconds per frame.",
            "",
            "| Rectangles | " + " | ".join(title for _, title in CLIP_BACKENDS) + " |",
            "|---:|" + "---:|" * len(CLIP_BACKENDS),
        ]
        for count in sorted(clips):
            cells = [f"{clips[count][name]:.2f}" if name in clips[count] else "–"
                for name, _ in CLIP_BACKENDS]
            lines.append(f"| {count} | " + " | ".join(cells) + " |")
    if dispatches:
        lines += [
            "",
            "## A message every view hears",
            "",
            "What `msg_window_activated` costs in a window of *n* views (ADR-150): "
            "the walk over the window's views, whose hooks may take views out. "
            "In the second column the first view's hook takes the last view out "
            "and puts it back, so that the walk looks the views left up among the "
            "window's views. Microseconds per message.",
            "",
            "| Views | " + " | ".join(title for _, title in DISPATCH_KINDS) + " |",
            "|---:|" + "---:|" * len(DISPATCH_KINDS),
        ]
        for count in sorted(dispatches):
            cells = [f"{dispatches[count][name]:.1f}" if name in dispatches[count] else "–"
                for name, _ in DISPATCH_KINDS]
            lines.append(f"| {count} | " + " | ".join(cells) + " |")
    lines += [
        "",
        f"Measured on {context['date'][:10]} on {context['num_cpus']} CPUs at "
        f"{context['mhz_per_cpu']} MHz, Google Benchmark {context.get('library_version', '?')}.",
        "",
    ]
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_text("\n".join(lines), encoding="utf-8")


if __name__ == "__main__":
    main()
