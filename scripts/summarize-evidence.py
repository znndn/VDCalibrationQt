#!/usr/bin/env python3
"""Regenerate sanitized public-safe evidence summaries for VDCalibrationQt.

Reads local VDR recordings, comparison.txt files, MATLAB reference CSVs, and
optionally writetest JSON receipts. Never writes serial numbers, credentials,
backup payloads, or raw sensor frames into the output directory.
"""
import argparse
import csv
import hashlib
import json
import math
import pathlib
import re


SERIAL_RE = re.compile(r"(VDSuitFull|mHandPro|DreamsCapX1|VDSuit)\s*/\s*COM\d+\s*/\s*[^/\s]+\s*/\s*[0-9a-fA-F]+-[0-9a-fA-F]+")


def sanitize_text(text: str) -> str:
    return SERIAL_RE.sub(lambda m: re.sub(r"(/[^/]+/)[^/]+(/)", r"\1<redacted>\2", m.group(0)), text)


def read_tail_capture(vdr_path: pathlib.Path):
    with vdr_path.open("rb") as f:
        f.seek(0, 2)
        size = f.tell()
        f.seek(max(0, size - 4096))
        tail = f.read().decode("utf-8", errors="replace").splitlines()
    for line in reversed(tail):
        line = line.strip()
        if line.startswith("{") and '"end"' in line:
            o = json.loads(line)
            return o.get("end"), o.get("samples"), o.get("capture", {})
    return None, None, {}


def sha256_prefix(p: pathlib.Path) -> str:
    h = hashlib.sha256()
    with p.open("rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()[:16]


def read_nums(p: pathlib.Path):
    rows = []
    for line in p.read_text(encoding="utf-8").splitlines():
        line = line.strip()
        if line:
            rows.append([float(x) for x in line.split(",")])
    return rows


def check_vdr_clock_wraps(vdr_path: pathlib.Path):
    with vdr_path.open("r", encoding="utf-8") as f:
        hdr = json.loads(f.readline())
        if hdr.get("width") != 15:
            return None
        nodes = hdr["nodes"]
        width = hdr["width"]
        mins = [math.inf] * len(nodes)
        maxs = [-math.inf] * len(nodes)
        back = [0] * len(nodes)
        prev = [None] * len(nodes)
        for line in f:
            o = json.loads(line)
            if "end" in o:
                break
            for r in o["rows"]:
                present = r[0]
                for idx, nid in enumerate(nodes):
                    if present & (1 << nid):
                        st = r[2 + idx * width + 10]
                        if st < mins[idx]:
                            mins[idx] = st
                        if st > maxs[idx]:
                            maxs[idx] = st
                        if prev[idx] is not None and st < prev[idx]:
                            back[idx] += 1
                        prev[idx] = st
    body_period = (2**32 - 1) / 36.0 / 1e6
    glove_period = (2**32 - 1) / 100.0 / 1e6
    body_wraps = max(
        (int(maxs[i] // body_period) - int(mins[i] // body_period)
         for i, nid in enumerate(nodes)
         if nid < 17 and nid not in (5, 8) and math.isfinite(mins[i])),
        default=0,
    )
    glove_wraps = max(
        (int(maxs[i] // glove_period) - int(mins[i] // glove_period)
         for i, nid in enumerate(nodes)
         if (nid >= 17 or nid in (5, 8)) and math.isfinite(mins[i])),
        default=0,
    )
    return {"body_wraps": body_wraps, "glove_wraps": glove_wraps, "backsteps": sum(back)}


def parse_comparison_lsb(lines, max_param_err: float, all_rows_passed: bool):
    """Use the protocol quantizer's counts, including only active time corrections."""
    rows = [line for line in lines if line.split()[0].endswith(".params.csv")]
    if not any("quantized=" in line or "max_lsb=" in line for line in rows):
        return None
    seen = set()
    failed = []
    nt = max_lsb = 0
    for line in rows:
        name = pathlib.Path(line.split()[0]).name.lower()
        if name in seen:
            raise ValueError(f"Duplicate parameter result: {name}")
        seen.add(name)
        fields = re.findall(r"\b(?:quantized|max_lsb|n)=(\S+)", line)
        match = re.search(r" quantized=(9|10) max_lsb=(\d+) (PASS|FAIL)(?: first=\(\d+,\d+\))?$", line)
        if not match or len(fields) != 3 or not fields[0].isdigit() or int(fields[0]) < int(match[1]):
            raise ValueError(f"Incomplete or mixed parameter comparison format: {name}")
        nt += int(match[1]) == 10
        diff = int(match[2])
        max_lsb = max(max_lsb, diff)
        if match[3] != "PASS" or diff:
            failed.append(name)
    return {
        "source": "vdtool_compare_log",
        "estimated": False,
        "params9_count": 9 * len(seen),
        "time_count": nt,
        "max_param_abs_err": max_param_err,
        "lsb_diff": max_lsb,
        "passed": all_rows_passed and not failed,
        "failed_params": failed,
    }


def verify_lsb(mat_dir: pathlib.Path, max_param_err: float, all_rows_passed: bool = True):
    pfiles = sorted(mat_dir.glob("*.params.csv"))
    if not pfiles:
        return None
    n9 = 0
    nt = 0
    min_d9 = 0.5
    min_dt = 0.5
    for mf in pfiles:
        mr = read_nums(mf)[0]
        for k in range(9):
            n9 += 1
            d = abs((mr[k] * 1e4 - math.floor(mr[k] * 1e4)) - 0.5)
            min_d9 = min(min_d9, d)
        if len(mr) >= 10 and ("static" in mf.name or "gyr" in mf.name):
            nt += 1
            dt = abs((mr[9] * 1e9 - math.floor(mr[9] * 1e9)) - 0.5)
            min_dt = min(min_dt, dt)
    ok9 = max_param_err * 1e4 < min_d9
    okt = True if nt == 0 else (max_param_err * 1e9 < min_dt)
    return {
        "source": "legacy_float_estimate",
        "estimated": True,
        "limitation": (
            "Indirect float-error estimate from legacy comparison log and MATLAB CSVs; "
            "may count disabled time correction for static/gyr nodes."
        ),
        "params9_count": n9,
        "time_count": nt,
        "max_param_abs_err": max_param_err,
        "min_dist_half_lsb_9": min_d9,
        "min_dist_half_lsb_t": min_dt if nt else None,
        "lsb_diff": 0 if (ok9 and okt) else -1,
        "passed": ok9 and okt and all_rows_passed,
    }


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--vdr", required=True, help="Path to local .vdr file")
    ap.add_argument("--comparison", required=True, help="Path to comparison.txt")
    ap.add_argument("--matlab-dir", help="Optional MATLAB results directory for LSB proof")
    ap.add_argument("--out-comparison", help="Optional sanitized output path")
    args = ap.parse_args()

    vdr = pathlib.Path(args.vdr)
    cmp_path = pathlib.Path(args.comparison)
    raw = cmp_path.read_bytes()
    if raw.startswith((b"\xff\xfe", b"\xfe\xff")):
        text = raw.decode("utf-16", errors="replace")
    else:
        text = raw.decode("utf-8-sig", errors="replace")
    lines = [l.strip() for l in text.splitlines() if l.strip()]
    max_param = 0.0
    max_all = 0.0
    worst = ""
    passed = 0
    for l in lines:
        parts = l.split()
        mx = float([p[4:] for p in parts if p.startswith("max=")][0])
        if l.endswith("PASS"):
            passed += 1
        if mx >= max_all:
            max_all = mx
            worst = parts[0]
        if ".params.csv" in parts[0] and mx >= max_param:
            max_param = mx
    batches, samples, cap = read_tail_capture(vdr)
    clocks = check_vdr_clock_wraps(vdr)
    all_rows_passed = passed == len(lines)
    lsb = parse_comparison_lsb(lines, max_param, all_rows_passed)
    if lsb is None and args.matlab_dir:
        lsb = verify_lsb(pathlib.Path(args.matlab_dir), max_param, all_rows_passed)
    result = {
        "vdr_sha256_16": sha256_prefix(vdr),
        "rows": samples,
        "batches": batches,
        "passed": passed,
        "total": len(lines),
        "max_abs_err": max_all,
        "worst_matrix": worst,
        "max_param_abs_err": max_param,
        "capture": cap,
        "clocks": clocks,
        "lsb": lsb,
    }
    if args.out_comparison:
        out_p = pathlib.Path(args.out_comparison)
        out_p.parent.mkdir(parents=True, exist_ok=True)
        out_p.write_text(sanitize_text("\n".join(lines) + "\n"), encoding="utf-8")
    print(json.dumps(result, indent=2, ensure_ascii=False))


if __name__ == "__main__":
    main()
