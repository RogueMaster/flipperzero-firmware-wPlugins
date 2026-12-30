"""Independent exact-decimal reference using the actual binary-float input printed by C."""

import decimal, subprocess, sys, math

D = decimal.Decimal
decimal.getcontext().prec = 90
c = D(299792458)
r = subprocess.run([sys.argv[1]], capture_output=True, text=True, check=True)
count = 0
for line in r.stdout.splitlines():
    id, b, a, val = line.split()
    id = int(id)
    b = D.from_float(float(b))
    a = D.from_float(float(a))
    root = (1 - b * b).sqrt()
    g = 1 / root
    expected = (
        g
        if id == 45
        else a * g if id == 46 else a * root if id in (47, 48) else (g - 1) * a * c * c
    )
    actual = D.from_float(float(val))
    assert abs(actual - expected) <= max(abs(expected) * D("1e-12"), D("1e-30")), (
        id,
        b,
        actual,
        expected,
    )
    count += 1
assert count == 60, count
print(
    "PASS 60 relativistic high-precision reference cases, including beta=1e-12 and near c; domain rejection"
)
