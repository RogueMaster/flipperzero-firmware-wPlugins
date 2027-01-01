"""Compile the same converter as the FAP and independently unpack its output."""

import os
import random
import subprocess
import tempfile
from itertools import groupby
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
VOLPE = ROOT.parents[1] / "SubGhz" / "SubGhz_Doorbell_Volpe"
HEADER = b"""Filetype: Flipper SubGhz RAW File
Version: 1
Frequency: 433920000
Preset: FuriHalSubGhzPresetOok650Async
Protocol: RAW
"""


def raw(runs: list[int]) -> bytes:
    lines = [
        "RAW_Data: " + " ".join(map(str, runs[i : i + 99]))
        for i in range(0, len(runs), 99)
    ]
    return HEADER + "\r\n".join(lines).encode()


def unpack(data: bytes) -> list[int]:
    fields = dict(line.split(": ", 1) for line in data.decode().splitlines())
    n = int(fields["Bit"])
    assert fields["Protocol"] == "BinRAW"
    assert fields["Bit_RAW"] == str(n) and 0 < n <= 4096
    packed = bytes.fromhex(fields["Data_RAW"])
    assert len(packed) == (n + 7) // 8
    stream = f"{int.from_bytes(packed, 'big'):0{n}b}"
    assert len(stream) == n
    te = int(fields["TE"])
    return [
        (1 if bit == "1" else -1) * te * len(list(group))
        for bit, group in groupby(stream)
    ]


def main() -> None:
    with tempfile.TemporaryDirectory() as temp:
        exe = Path(temp) / "check.exe"
        cc = os.environ.get("CC", "cc")
        command = [cc, "cc"] if Path(cc).stem == "zig" else [cc]
        subprocess.run(
            command
            + [
                "-std=c11",
                "-Wall",
                "-Wextra",
                "-Werror",
                "-O2",
                "convert.c",
                "tests/host.c",
                "-o",
                str(exe),
            ],
            cwd=ROOT,
            check=True,
        )
        count = 0

        stats: list[int] = []

        def run(data: bytes, mode: str = "auto", expected: int = 0) -> bytes:
            nonlocal count
            stats.clear()
            result = subprocess.run(
                [str(exe), mode], input=data, capture_output=True, timeout=5
            )
            assert result.returncode == expected, (
                count,
                result.returncode,
                result.stderr,
            )
            if expected == 0:
                stats.extend(map(int, result.stderr.split()))
                assert len(stats) == 5
            count += 1
            return result.stdout.replace(b"\r\n", b"\n")

        rng = random.Random(32768)
        for size in range(2, 102):
            runs = [rng.randint(3, 37) * (-1) ** (i + size) for i in range(size)]
            assert unpack(run(raw(runs))) == runs
        for seq in ([1, -4095], [1000000, -1000000], [300, -900] * 1024):
            assert unpack(run(raw(seq))) == seq
        long = [120, -360, 240, -480] * 1500
        assert unpack(run(raw(long))) == long[:4]
        run(raw(long[:-1] + [-479]), expected=3)
        jitter = [302, -897, 301, -902] * 40
        decoded = unpack(run(raw(jitter)))
        assert len(decoded) == len(jitter)
        assert all(abs(a - b) <= abs(a) / 10 for a, b in zip(jitter, decoded))
        for bad in (b"", b"10 10", b"0 -1", b"1 -1000001", b"5 -2x", b"1 -2\x00"):
            run(HEADER + b"RAW_Data: " + bad, expected=2)
        run(raw([10, -20]).replace(b"Ook650Async", b"Custom"), expected=2)
        # Decode the output independently, including MDMCFG4 and MDMCFG3.
        for high, low, baud in [
            (500, 500, 3794),
            (150, 350, 9596),
            (50, 75, 38383),
            (20, 30, 76767),
            (14, 17, 130920),
            (7, 13, 230103),
        ]:
            stream = raw([high, -low] * 1600)
            output = run(stream)
            hz, duty, n, selected, rebuilt = stats
            assert hz == round(1e6 / (high + low)) and n == 1600
            assert abs(duty - high * 100 / (high + low)) <= 0.5
            assert selected == baud and rebuilt, stats
            assert b"Frequency: 433920000" in output
            values = unpack(output)
            assert values == [high, -low] * (len(values) // 2)
            if baud == 3794:
                assert b"Preset: FuriHalSubGhzPresetOok650Async" in output
            else:
                config = output.split(b"Custom_preset_data: ")[1].splitlines()[0]
                pairs = bytes.fromhex(config.decode())[:-10]
                regs = dict(zip(pairs[::2], pairs[1::2]))
                actual = (256 + regs[17]) * 2 ** (regs[16] & 15) * 26e6 / 2**28
                assert round(actual) == selected and regs[18] == 0x30
            assert b"Preset: FuriHalSubGhzPresetOok650Async" in run(stream, "original")

        for rate in (100, 433, 1024, 2400, 4096, 8000, 16384, 22050, 32768, 40000):
            wave = []
            for i in range(3000):
                start = round(i * 1e6 / rate)
                end = round((i + 1) * 1e6 / rate)
                width = round(0.42e6 / rate) + rng.randint(-1, 1)
                wave.extend([width, width - (end - start)])
            decoded = unpack(run(raw(wave)))
            measured = len(decoded) * 500000 / sum(map(abs, decoded))
            assert abs(measured / rate - 1) < 0.001, (rate, measured)
            assert abs(stats[0] - rate) <= 1 and stats[-1] == 1
            assert abs(sum(decoded[::2]) / sum(map(abs, decoded)) - 0.42) < 0.025

        parts = [50, -150] * 200 + [50, -20000]
        assert unpack(run(raw(parts * 10))) == parts
        assert stats[:2] == [5000, 25]
        pwm = [50, -150, 150, -50] * 800
        assert unpack(run(raw(pwm))) == pwm[:4]
        assert stats[0] == 0 and not stats[-1]
        run(raw([20, -40] * 1500 + [50, -50] * 30), expected=3)
        fsk = raw([20, -30] * 100).replace(b"Ook650", b"2FSKDev238")
        assert b"2FSKDev238Async" in run(fsk)
        assert not stats[0] and not stats[3]
        custom = raw([14, -16] * 80).replace(
            b"Ook650Async",
            b"Custom\nCustom_preset_module: CC1101\nCustom_preset_data: "
            b"02 0D 08 32 12 30 10 67 11 32 00 00 00 50 00 00 00 00 00 00",
        )
        assert b"10 6C 11 4A 00 00 00 50" in run(custom)
        assert b"10 67 11 32" in run(custom, "original")
        print("Checked six OOK rates, fractional timing, gaps, PWM, custom and FSK.")
        if VOLPE.exists():
            reference = VOLPE / "Volpe_327700"
            original = (VOLPE / "Volpe326_99.sub").read_bytes()
            clean = (reference / "Volpe_32k_RAW.sub").read_bytes()
            good = (reference / "Volpe_32k_Bin.sub").read_bytes()
            assert run(original, "volpe") == good
            assert run(clean) == good
            assert stats[:4] == [32768, 46, 16384, 130920]
            assert run(clean, "original") == good
            run(original, expected=3)
            run(good, expected=2)
            print("Both Volpe paths are byte-identical to the reference.")
        else:
            print("Local Volpe fixture directory absent. Skipping reference checks.")
        print(f"Passed {count} converter cases.")


if __name__ == "__main__":
    main()
