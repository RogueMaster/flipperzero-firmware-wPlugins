import json
import unittest
from datetime import datetime, timedelta, timezone
from pathlib import Path

from tools.solar_reference import solar_position


CONTROL_POINTS = Path(__file__).with_name("control_points.json")


class SolarReferenceTest(unittest.TestCase):
    def test_noaa_control_points(self) -> None:
        cases = json.loads(CONTROL_POINTS.read_text(encoding="utf-8"))
        self.assertEqual(len(cases), 18)

        for case in cases:
            with self.subTest(case=case["name"]):
                zone = timezone(timedelta(hours=case["utcOffset"]))
                moment = datetime.fromisoformat(case["localTime"]).replace(tzinfo=zone)
                position = solar_position(moment, case["latitude"], case["longitude"])

                azimuth_error = abs(
                    (position.azimuth - case["noaaAzimuth"] + 180.0) % 360.0 - 180.0
                )
                self.assertLessEqual(azimuth_error, 0.5)
                self.assertLessEqual(
                    abs(position.elevation - case["noaaElevation"]),
                    0.6,
                )

    def test_naive_datetime_is_rejected(self) -> None:
        with self.assertRaises(ValueError):
            solar_position(datetime(2026, 6, 21, 12), 48.7, 44.5)


if __name__ == "__main__":
    unittest.main()
