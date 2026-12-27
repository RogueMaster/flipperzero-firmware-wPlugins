"""Offline HTML rendering of the same versioned summary written as JSON."""

from html import escape
import json

from .analysis import range_text, time_text


def e(value):
    return escape(str(value), quote=True)


def number(value):
    return "Unavailable" if value is None else f"{value:g}"


def mhz(bounds):
    return "Unavailable" if bounds is None else range_text(bounds)


def seconds(window):
    if window is None:
        return "Unavailable"
    return (
        time_text(window[0])
        if window[0] == window[1]
        else " to ".join(time_text(t) for t in window)
    )


def percent(value):
    return "Unavailable" if value is None else f"{100 * value:.1f}%"


def evidence(item):
    return (
        f'{seconds(item["time_window_ms"])} · {mhz(item["frequency_range_hz"])} · '
        f'{item["sample_count"]:,} samples'
    )


def table(columns, rows):
    return (
        '<div class="scroll"><table><thead><tr>'
        + "".join(f'<th scope="col">{e(c)}</th>' for c in columns)
        + "</tr></thead><tbody>"
        + "".join(
            "<tr>" + "".join(f"<td>{e(v)}</td>" for v in row) + "</tr>" for row in rows
        )
        + "</tbody></table></div>"
    )


def plot(reports):
    plotted = []
    for report in reports:
        for r in report.get("ranges", []):
            if r["primary_time_series"] and r["valid_samples"]:
                plotted.append((report["label"], r))
    if not plotted:
        return "<p>No eligible samples in the selected range are available for a time plot.</p>"
    width = 840
    row_height = 155
    height = row_height * len(plotted)
    x0, x1 = 70, 810
    lines = [
        f'<svg viewBox="0 0 {width} {height}" role="img" aria-labelledby="plot-title plot-desc">',
        '<title id="plot-title">Received power over time in each recording’s selected range</title>',
        '<desc id="plot-desc">Each dot shows a time-bucket median. Missing buckets are blank. '
        "Orange markers show intervals over ten seconds.</desc>",
    ]
    for index, (label, r) in enumerate(plotted):
        offset = index * row_height
        y0, y1 = offset + 34, offset + 115
        values = [
            b["median_dbm"] for b in r["time_buckets"] if b["median_dbm"] is not None
        ]
        low, high = min(values), max(values)
        low -= 3
        high += 3
        duration = max(1, r["time_window_ms"][1])
        lines.append(
            f'<text x="{x0}" y="{offset + 18}">{e(label)} · {e(mhz(r["frequency_range_hz"]))}</text>'
        )
        for level in (low, high):
            y = y1 - (level - low) / (high - low) * (y1 - y0)
            lines.extend(
                [
                    f'<line x1="{x0}" y1="{y:g}" x2="{x1}" y2="{y:g}" class="grid"/>',
                    f'<text x="3" y="{y + 4:g}">{level:g} dBm</text>',
                ]
            )
        for b in r["time_buckets"]:
            middle = (b["start_ms"] + b["end_ms"]) / 2
            x = x0 + middle / duration * (x1 - x0)
            if b["interval_gaps"]:
                lines.append(
                    f'<line x1="{x:g}" y1="{y0}" x2="{x:g}" y2="{y1}" class="gap"><title>'
                    f'{b["interval_gaps"]} long sweep interval(s)</title></line>'
                )
            if b["median_dbm"] is None:
                continue
            y = y1 - (b["median_dbm"] - low) / (high - low) * (y1 - y0)
            lines.append(
                f'<circle cx="{x:g}" cy="{y:g}" r="3"><title>'
                f'{seconds([b["start_ms"], b["end_ms"]])}: {b["median_dbm"]:g} dBm, '
                f'{b["sample_count"]} samples</title></circle>'
            )
        lines.extend(
            [
                f'<text x="{x0}" y="{offset + 138}">0 s</text>',
                f'<text x="{x1}" y="{offset + 138}" text-anchor="end">{time_text(r["time_window_ms"][1])}</text>',
            ]
        )
    lines.append("</svg>")
    return (
        "<figure>"
        + "".join(lines)
        + "<figcaption>Median of the strongest reading per eligible sweep within each time bucket. "
        "Blank buckets have no eligible samples. Orange markers indicate sweep intervals over 10 seconds. "
        "Time is relative to the first sweep timestamp of each recording.</figcaption></figure>"
    )


def leading_change(comparison):
    return max(
        (r for r in comparison["ranges"] if r["status"] == "supported_change"),
        key=lambda r: abs(r["median_difference_db"]),
    )


def comparison_section(comparison):
    if not comparison:
        return ""
    text = ["<section><h2>Two-run comparison</h2>"]
    if comparison["status"] == "excluded":
        text.append(
            "<p>These recordings cannot be compared under the screening rules.</p>"
        )
    elif comparison["status"] == "no_supported_change":
        text.append("<p>No supported change met the screening rules.</p>")
    else:
        text.append("<ul>")
        for r in comparison["ranges"]:
            if r["status"] != "supported_change":
                continue
            direction = "higher" if r["median_difference_db"] > 0 else "lower"
            change = (
                f'In {e(comparison["labels"][1])}, the median of sweep maxima at '
                f'{e(mhz(r["frequency_range_hz"]))} was {abs(r["median_difference_db"]):g} dB {direction} '
                f'than in {e(comparison["labels"][0])}. '
            )
            text.append(
                f"<li>{change}Both chronological halves met the 6 dB threshold. "
                f'First run {e(seconds(r["left"]["observed_time_window_ms"]))}, '
                f'{r["left"]["valid_samples"]:,} sweeps. Second run '
                f'{e(seconds(r["right"]["observed_time_window_ms"]))}, {r["right"]["valid_samples"]:,} sweeps.</li>'
            )
        text.append("</ul>")
    text.append(
        "<p>The comparison screens for consistent median changes. It does not establish statistical significance "
        "or calibrated accuracy.</p>"
    )
    if comparison["warnings"]:
        text.append(
            "<ul>"
            + "".join(f"<li>{e(w)}</li>" for w in comparison["warnings"])
            + "</ul>"
        )
    if comparison["ranges"]:
        text.append(
            table(
                [
                    "Range",
                    "Median difference (dB)",
                    "First half (dB)",
                    "Second half (dB)",
                    "First eligible / excluded",
                    "Second eligible / excluded",
                    "Result",
                ],
                [
                    [
                        r["name"],
                        number(r["median_difference_db"]),
                        *map(number, r["half_differences_db"]),
                        f'{r["left"]["valid_samples"]} / {r["left"]["excluded_sweeps"]}',
                        f'{r["right"]["valid_samples"]} / {r["right"]["excluded_sweeps"]}',
                        r["status"].replace("_", " "),
                    ]
                    for r in comparison["ranges"]
                ],
            )
        )
    text.append("</section>")
    return "".join(text)


def report_overview(report, omit_first=False):
    inspection = (
        ' · <strong class="inspection">Inspection only</strong>'
        if report["integrity"] in ("incomplete", "corrupt")
        else ""
    )
    lines = [
        f'<section><h2>{e(report["label"])}</h2>',
        f'<p class="status">File integrity <strong>{e(report["integrity"])}</strong> · '
        f'Survey quality <strong>{e(report["quality"])}</strong>{inspection}</p>',
    ]
    if survey := report.get("survey"):
        lines.append(
            f'<p>{survey["rows"]:,} recovered sweeps · {survey["supported_valid_visits"]:,} valid supported-band visits · '
            f'{time_text(survey["elapsed_ms"])} elapsed.</p>'
        )
        if report["stop_reason"]:
            lines.append(f'<p>Stop reason: {e(report["stop_reason"])}.</p>')
        elif report["settings"]["format"] == "sgs1":
            lines.append("<p>Stop reason: unknown (no trusted final marker).</p>")
        if report["settings"]["format"] == "sgs1":
            edge = next(
                c for c in report["centers"] if c["frequency_hz"] == 348_000_000
            )
            valid = edge["valid_samples"]
            if not valid:
                lines.append(
                    '<p class="inspection"><strong>348.00 MHz edge unavailable.</strong> No valid readings.</p>'
                )
            elif valid < survey["rows"]:
                lines.append(
                    f'<p class="inspection"><strong>348.00 MHz edge partially available.</strong> '
                    f'{valid:,} of {survey["rows"]:,} valid readings.</p>'
                )
    for i, finding in enumerate(report["findings"]):
        if not (i == 0 and omit_first):
            lines.append(f'<p>{e(finding["text"])}</p>')
        lines.append(f'<p class="evidence">{e(evidence(finding["evidence"]))}</p>')
        if thirds := finding.get("temporal_thirds"):
            lines.append(
                table(
                    ["Period", "Time window", "Median (dBm)", "Eligible sweeps"],
                    [
                        [
                            t["name"].capitalize(),
                            seconds(t["time_window_ms"]),
                            number(t["median_dbm"]),
                            t["valid_samples"],
                        ]
                        for t in thirds
                    ],
                )
            )
    if report["warnings"]:
        lines.append(
            "<ul>" + "".join(f"<li>{e(w)}</li>" for w in report["warnings"]) + "</ul>"
        )
    lines.append("</section>")
    return "".join(lines)


def details(report):
    lines = [
        f'<section><h2>Measurements · {e(report["label"])}</h2>',
        '<dl><dt>SHA-256</dt><dd class="digest">'
        + e(report.get("digest_sha256") or "Unavailable")
        + "</dd><dt>Input bytes</dt><dd>"
        + e(report.get("input_bytes"))
        + "</dd></dl>",
    ]
    if not report.get("settings"):
        return "".join(lines) + "</section>"
    config = report["settings"]
    survey = report["survey"]
    lines.append(
        table(
            ["Setting", "Value"],
            [
                ["Format", config["format"]],
                ["Start clock (local, zone unknown)", config["clock_local"]],
                ["Time basis", config["time_basis"]],
                ["Preset", config["preset"]],
                ["Gain", config["gain"]],
                ["Nominal bandwidth (Hz)", number(config["nominal_bandwidth_hz"])],
                ["Bandwidth basis", config["bandwidth_source"]],
                ["Settling time (ms)", config["settle_ms"]],
                ["Origin (Hz)", config["origin_hz"]],
                ["Step (Hz)", config["step_hz"]],
                ["Recorded threshold (dBm)", config["recorded_threshold_dbm"]],
                ["Power", survey["power"]],
                ["Motion", survey["motion"]],
                [
                    "USB transitions",
                    (
                        survey["usb_transition_sweeps"]
                        if config["format"] == "sgs1"
                        else "Unknown"
                    ),
                ],
                [
                    "Battery min/max (%)",
                    f'{number(survey["battery_min_percent"])} / {number(survey["battery_max_percent"])}',
                ],
                [
                    "Revisit interval median/worst (ms)",
                    f'{number(survey["sweep_interval_median_ms"])} / {number(survey["sweep_interval_worst_ms"])}',
                ],
                ["Intervals over 10 s", survey["sweep_intervals_over_10s"]],
                [
                    "Worst sweep duration (ms)",
                    number(survey["sweep_duration_worst_ms"]),
                ],
                [
                    "Sweep durations over 10 s",
                    (
                        survey["sweep_durations_over_10s"]
                        if config["format"] == "sgs1"
                        else "Unknown"
                    ),
                ],
                ["Excluded row candidates", survey["excluded_row_candidates"]],
                [
                    "Full-grid eligible/excluded sweeps",
                    f'{survey["full_grid_eligible_sweeps"]} / {survey["full_grid_excluded_sweeps"]}',
                ],
                ["Discarded bytes", report["discarded_bytes"]],
            ],
        )
    )
    if survey["failure_reason_rows"] is not None:
        failures = survey["failure_reason_rows"]
        lines.append(
            "<h3>Recorded failure reasons</h3><p>Counts are sweep rows. A row can have more than one reason.</p>"
            + table(
                ["Reason", "Rows"],
                [
                    ["Tune", failures.get("tune", 0)],
                    ["Receive", failures.get("receive", 0)],
                    ["Invalid reading", failures.get("invalid reading", 0)],
                ],
            )
        )
    lines.append(
        "<h3>Coverage by band</h3>"
        + table(
            [
                "Band",
                "Recorded / expected centers",
                "Valid visits",
                "Missing visits",
                "Valid share",
                "Eligible / excluded sweeps",
            ],
            [
                [
                    mhz(b["frequency_range_hz"]),
                    f'{b["recorded_centers"]} / {b["expected_full_grid_centers"]}',
                    b["valid_visits"],
                    b["missing_visits"],
                    percent(b["valid_visit_fraction"]),
                    f'{b["eligible_sweeps"]} / {b["excluded_sweeps"]}',
                ]
                for b in survey["bands"]
            ],
        )
    )
    lines.append(
        "<h3>Selected ranges and time windows</h3><p>Range median is the median of the strongest reading per eligible sweep. "
        "A sweep is eligible for a range only if all selected centers have valid readings.</p>"
        + table(
            [
                "Range",
                "Time window",
                "Median of sweep maxima (dBm)",
                "Peak (dBm)",
                "Visits above threshold",
                "Eligible / excluded sweeps",
            ],
            [
                [
                    r["name"],
                    seconds(r["time_window_ms"]),
                    number(r["median_dbm"]),
                    number(r["peak_dbm"]),
                    percent(r["fraction_above_threshold"]),
                    f'{r["valid_samples"]} / {r["excluded_sweeps"]}',
                ]
                for r in report["ranges"]
            ],
        )
    )
    lines.append(
        "<h3>Sampled centers</h3>"
        + table(
            [
                "Center (MHz)",
                "Median (dBm)",
                "Peak (dBm)",
                "Visits above threshold",
                "Valid / missing visits",
            ],
            [
                [
                    f'{c["frequency_hz"] / 1e6:g}',
                    number(c["median_dbm"]),
                    number(c["peak_dbm"]),
                    percent(c["fraction_above_threshold"]),
                    f'{c["valid_samples"]} / {c["missing_visits"]}',
                ]
                for c in report["centers"]
                if c["supported_window"] or c["valid_samples"]
            ],
        )
    )
    lines.append("</section>")
    return "".join(lines)


CSS = """
:root { color-scheme: light; font-family: system-ui, sans-serif; background:#f4f5f2; color:#192b29 }
body { max-width:1100px; margin:auto; padding:32px 20px 80px; line-height:1.5 }
h1 { font-size:2.2rem; letter-spacing:-.04em; margin-bottom:.25rem }
h2 { font-size:1.25rem; margin-top:0 } h3 { font-size:1rem; margin:1.5rem 0 .5rem }
section,figure { border:1px solid #d7dfda; background:white; padding:20px; margin:20px 0 }
.status { color:#304a42 } .inspection { color:#8a331f } .evidence,figcaption { color:#53675f; font-size:.9rem }
.scroll { overflow-x:auto } table { border-collapse:collapse; width:100%; font-size:.9rem; font-variant-numeric:tabular-nums }
th,td { padding:.5rem; border-bottom:1px solid #dce3de; text-align:left; vertical-align:top }
th { background:#edf2ef } td { overflow-wrap:anywhere }
svg { display:block; width:100%; height:auto; font-size:12px } .grid { stroke:#c9d5ce }
circle { fill:#176a57 } .gap { stroke:#ad6022; stroke-dasharray:4 3 }
.digest { overflow-wrap:anywhere; font-family:monospace } dt { font-weight:600 }
@media print { body { padding:0; background:white } section,figure { break-inside:avoid-page } }
"""


def html(summary):
    reports = summary["recordings"]
    comparison = summary["comparison"]
    if comparison and comparison["status"] == "supported_change":
        strongest = leading_change(comparison)
        direction = "higher" if strongest["median_difference_db"] > 0 else "lower"
        first_sentence = (
            f'In {comparison["labels"][1]}, the median of sweep maxima at '
            f'{mhz(strongest["frequency_range_hz"])} was {abs(strongest["median_difference_db"]):g} dB '
            f'{direction} than in {comparison["labels"][0]}.'
        )
        for key in ("power", "motion"):
            left, right = (r["survey"][key] for r in reports)
            if left != right or "unknown" in (left, right):
                first_sentence += (
                    f" {key.capitalize()} differs or is unknown ({left}, {right})."
                )
        for recording in reports:
            if recording.get("stop_reason") in ("battery", "space"):
                first_sentence += f' {recording["label"]} stopped early because of {recording["stop_reason"]}.'
    elif comparison and comparison["status"] == "no_supported_change":
        first_sentence = "No supported change met the two-run screening rules."
    elif comparison:
        first_sentence = "The recordings cannot support a two-run comparison under the screening rules."
    else:
        first_sentence = reports[0]["findings"][0]["text"]
    return (
        '<!doctype html><html lang="en"><head><meta charset="utf-8">'
        '<meta name="viewport" content="width=device-width, initial-scale=1">'
        "<meta http-equiv=\"Content-Security-Policy\" content=\"default-src 'none'; style-src 'unsafe-inline'\">"
        "<title>Flipper Survey report</title><style>" + CSS + "</style></head><body>"
        "<h1>Flipper Survey report</h1><p>" + e(first_sentence) + "</p>"
        "<p>dBm is received power relative to 1 milliwatt. A less negative reading means more received power. "
        f'Visit fractions use valid samples strictly above {summary["threshold_dbm"]:g} dBm. Each sample is a brief visit. '
        "Short transmissions can occur between visits. The measurements cannot identify transmitters or inventory devices.</p>"
        + "".join(
            report_overview(r, not comparison and i == 0) for i, r in enumerate(reports)
        )
        + "<h2>Received power over time</h2>"
        + plot(reports)
        + comparison_section(comparison)
        + "<section><h2>Next measurement</h2><p>"
        + e(summary["next_measurement"])
        + "</p></section>"
        + "".join(details(r) for r in reports)
        + "</body></html>\n"
    )


def write_reports(directory, summary):
    directory.mkdir()
    with (directory / "summary.json").open("x", encoding="utf-8") as out:
        json.dump(
            summary, out, separators=(",", ":"), ensure_ascii=False, allow_nan=False
        )
        out.write("\n")
    with (directory / "report.html").open("x", encoding="utf-8") as out:
        out.write(html(summary))
