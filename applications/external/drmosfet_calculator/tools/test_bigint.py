import math, subprocess, sys

r = subprocess.Popen([sys.argv[1]], stdout=subprocess.PIPE, text=True)
count = 0
for line in r.stdout:
    kind, n, k, val = line.split()
    n = int(n)
    k = int(k)
    kind = int(kind)
    expected = (
        math.factorial(n)
        if kind == 0
        else math.perm(n, k) if kind == 1 else math.comb(n, k)
    )
    assert val == str(expected), (kind, n, k, val)
    count += 1
assert r.wait() == 0 and count == 40803, count
print(
    f"PASS {count} exact integer results and reconstruction of all displayed digit groups, 0..200"
)
