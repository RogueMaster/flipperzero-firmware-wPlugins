import ctypes
import json
import subprocess
import tempfile
import unittest
from datetime import datetime, timedelta, timezone
from pathlib import Path


PROJECT_ROOT = Path(__file__).resolve().parent.parent
CONTROL_POINTS = Path(__file__).with_name("control_points.json")


class SunDateTime(ctypes.Structure):
    _fields_ = [
        ("year", ctypes.c_uint16),
        ("month", ctypes.c_uint8),
        ("day", ctypes.c_uint8),
        ("hour", ctypes.c_uint8),
        ("minute", ctypes.c_uint8),
        ("second", ctypes.c_uint8),
    ]


class SunPosition(ctypes.Structure):
    _fields_ = [("azimuth", ctypes.c_double), ("elevation", ctypes.c_double)]


class SunCTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.temp_dir = tempfile.TemporaryDirectory(prefix="sun_c_test_")
        library_path = Path(cls.temp_dir.name) / "libsun.so"
        subprocess.run(
            [
                "cc",
                "-std=c11",
                "-Wall",
                "-Wextra",
                "-Werror",
                "-shared",
                "-fPIC",
                str(PROJECT_ROOT / "sun.c"),
                "-lm",
                "-o",
                str(library_path),
            ],
            check=True,
        )
        cls.library = ctypes.CDLL(str(library_path))
        cls.library.sun_calculate.argtypes = [
            ctypes.POINTER(SunDateTime),
            ctypes.c_int,
            ctypes.c_double,
            ctypes.c_double,
        ]
        cls.library.sun_calculate.restype = SunPosition
        cls.library.sun_approximate_position.argtypes = [
            ctypes.POINTER(SunDateTime),
            ctypes.c_bool,
        ]
        cls.library.sun_approximate_position.restype = SunPosition
        cls.library.sun_datetime_from_unix.argtypes = [
            ctypes.c_int64,
            ctypes.POINTER(SunDateTime),
        ]
        cls.library.sun_north_angle_on_screen.argtypes = [
            ctypes.c_double,
            ctypes.c_double,
        ]
        cls.library.sun_north_angle_on_screen.restype = ctypes.c_double

    @classmethod
    def tearDownClass(cls) -> None:
        cls.temp_dir.cleanup()

    def test_noaa_control_points(self) -> None:
        cases = json.loads(CONTROL_POINTS.read_text(encoding="utf-8"))
        self.assertEqual(len(cases), 18)

        for case in cases:
            with self.subTest(case=case["name"]):
                local_time = datetime.fromisoformat(case["localTime"])
                date_time = SunDateTime(
                    local_time.year,
                    local_time.month,
                    local_time.day,
                    local_time.hour,
                    local_time.minute,
                    local_time.second,
                )
                position = self.library.sun_calculate(
                    ctypes.byref(date_time),
                    case["utcOffset"],
                    case["latitude"],
                    case["longitude"],
                )
                azimuth_error = abs(
                    (position.azimuth - case["noaaAzimuth"] + 180.0) % 360.0 - 180.0
                )
                self.assertLessEqual(azimuth_error, 0.5)
                self.assertLessEqual(
                    abs(position.elevation - case["noaaElevation"]), 0.6
                )

    def test_north_angle_on_screen(self) -> None:
        self.assertAlmostEqual(self.library.sun_north_angle_on_screen(90.0, 90.0), 0.0)
        self.assertAlmostEqual(
            self.library.sun_north_angle_on_screen(180.0, 0.0), 180.0
        )
        self.assertAlmostEqual(
            self.library.sun_north_angle_on_screen(208.16, 60.0),
            211.84,
        )

    def test_approximate_position(self) -> None:
        for northern, expected_azimuths in (
            (True, {6: 90.0, 12: 180.0, 18: 270.0}),
            (False, {6: 90.0, 12: 0.0, 18: 270.0}),
        ):
            for hour, expected_azimuth in expected_azimuths.items():
                with self.subTest(northern=northern, hour=hour):
                    date_time = SunDateTime(2026, 11, 28, hour, 0, 0)
                    position = self.library.sun_approximate_position(
                        ctypes.byref(date_time), northern
                    )
                    self.assertAlmostEqual(position.azimuth, expected_azimuth)
                    if hour < 18:
                        self.assertGreater(position.elevation, 0.0)
                    else:
                        self.assertLess(position.elevation, 0.0)

    def test_unix_datetime_conversion(self) -> None:
        expected = datetime(2026, 12, 21, 23, 59, 58, tzinfo=timezone.utc)
        date_time = SunDateTime()
        self.library.sun_datetime_from_unix(
            int(expected.timestamp()), ctypes.byref(date_time)
        )

        self.assertEqual(
            (
                date_time.year,
                date_time.month,
                date_time.day,
                date_time.hour,
                date_time.minute,
                date_time.second,
            ),
            (2026, 12, 21, 23, 59, 58),
        )


if __name__ == "__main__":
    unittest.main()
