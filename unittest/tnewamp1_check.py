#!/usr/bin/env python3
"""
Compares the 700C (newamp1) C port output from tnewamp1 against reference
vectors saved by octave/tnewamp1.m, so the port can be tested without GNU
Octave.  The comparisons and tolerances are the same as octave/tnewamp1.m:
for each quantity, the sum of the absolute errors divided by the longest
dimension must be less than the tolerance.

  usage: tnewamp1_check.py tnewamp1_ref.txt.gz tnewamp1_out.txt

The reference depends on the C analysis (c2sim) of hts1a, as well as the
Octave newamp1 code, so it needs to be regenerated if either changes.  See
the usage notes in octave/tnewamp1.m.

Pure Python (no numpy), so the default ctests need only Python 3.
"""

import gzip
import sys


def load_octave_text(filename):
    """Reads matrices from an Octave text format file, returns a dict of
    name: list of rows (complex values as Python complex)."""
    opener = gzip.open if filename.endswith(".gz") else open
    with opener(filename, "rt") as f:
        lines = f.read().split("\n")
    vars = {}
    i = 0
    while i < len(lines):
        if not lines[i].startswith("# name:"):
            i += 1
            continue
        name = lines[i].split(":", 1)[1].strip()
        header = {}
        i += 1
        while i < len(lines) and lines[i].startswith("#"):
            key, value = lines[i][1:].split(":", 1)
            header[key.strip()] = value.strip()
            i += 1
        complex_values = header["type"] == "complex matrix"
        rows, columns = int(header["rows"]), int(header["columns"])
        matrix = []
        for r in range(rows):
            fields = lines[i + r].split()
            if complex_values:
                row = []
                for field in fields:
                    re, im = field.strip("()").split(",")
                    row.append(complex(float(re), float(im)))
            else:
                row = [float(field) for field in fields]
            assert len(row) == columns, f"{name}: row {r} has {len(row)} values"
            matrix.append(row)
        i += rows
        vars[name] = matrix
    return vars


def columns(matrix, first, last):
    """columns first to last-1 of each row"""
    return [row[first:last] for row in matrix]


def check(a, b, name, tol=1e-3):
    """As check() in octave/autotest.m"""
    rows, cols = len(a), len(a[0])
    assert (rows, cols) == (len(b), len(b[0])), f"{name}: size mismatch"
    error = sum(abs(x - y) for row_a, row_b in zip(a, b) for x, y in zip(row_a, row_b))
    error /= max(rows, cols)
    ok = error < tol
    print(f"{name:.<25}: {'OK' if ok else 'FAIL'} ({error:f}, tolerance {tol:g})")
    return ok


def main():
    if len(sys.argv) != 3:
        print(__doc__)
        sys.exit(1)
    ref = load_octave_text(sys.argv[1])
    c = load_octave_text(sys.argv[2])
    max_amp = 80

    checks = [
        (ref["eq"], c["eq_c"], "Equaliser", 0.01),
        (ref["rate_K_surface"], c["rate_K_surface_c"], "rate_K_surface", 0.01),
        (ref["mean_f"], c["mean_c"], "mean", 0.01),
        (ref["rate_K_surface_"], c["rate_K_surface__c"], "rate_K_surface_", 0.01),
        (ref["interpolated_surface_"], c["interpolated_surface__c"], "interpolated_surface_", 0.01),
        (ref["Wo_"], columns(c["model__c"], 0, 1), "interpolated Wo_", 0.001),
        (ref["voicing_"], c["voicing__c"], "interpolated voicing", 1e-3),
        (ref["rate_L_Am_"], columns(c["model__c"], 2, max_amp + 2), "rate L Am surface ", 0.1),
        (ref["H"], columns(c["H_c"], 0, max_amp), "phase surface", 1e-3),
    ]
    passes = sum(check(*args) for args in checks)
    fails = len(checks) - passes
    print(f"passes: {passes} fails: {fails}")
    sys.exit(0 if fails == 0 else 1)


if __name__ == "__main__":
    main()
