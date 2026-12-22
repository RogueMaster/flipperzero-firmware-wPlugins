from __future__ import annotations

import math
from dataclasses import dataclass
from datetime import datetime, timezone


@dataclass(frozen=True)
class SolarPosition:
    azimuth: float
    elevation: float


def _radians(degrees: float) -> float:
    return math.radians(degrees)


def _julian_century(moment_utc: datetime) -> float:
    j2000 = datetime(2000, 1, 1, 12, tzinfo=timezone.utc)
    julian_day = 2451545.0 + (moment_utc - j2000).total_seconds() / 86400.0
    return (julian_day - 2451545.0) / 36525.0


def _geom_mean_longitude(t: float) -> float:
    return (280.46646 + t * (36000.76983 + 0.0003032 * t)) % 360.0


def _geom_mean_anomaly(t: float) -> float:
    return 357.52911 + t * (35999.05029 - 0.0001537 * t)


def _orbit_eccentricity(t: float) -> float:
    return 0.016708634 - t * (0.000042037 + 0.0000001267 * t)


def _obliquity_correction(t: float) -> float:
    seconds = 21.448 - t * (46.8150 + t * (0.00059 - t * 0.001813))
    mean_obliquity = 23.0 + (26.0 + seconds / 60.0) / 60.0
    omega = 125.04 - 1934.136 * t
    return mean_obliquity + 0.00256 * math.cos(_radians(omega))


def _apparent_solar_longitude(t: float) -> float:
    anomaly = _radians(_geom_mean_anomaly(t))
    center = (
        math.sin(anomaly) * (1.914602 - t * (0.004817 + 0.000014 * t))
        + math.sin(2.0 * anomaly) * (0.019993 - 0.000101 * t)
        + math.sin(3.0 * anomaly) * 0.000289
    )
    true_longitude = _geom_mean_longitude(t) + center
    omega = 125.04 - 1934.136 * t
    return true_longitude - 0.00569 - 0.00478 * math.sin(_radians(omega))


def _declination(t: float) -> float:
    obliquity = _radians(_obliquity_correction(t))
    longitude = _radians(_apparent_solar_longitude(t))
    return math.asin(math.sin(obliquity) * math.sin(longitude))


def _equation_of_time(t: float) -> float:
    obliquity = _radians(_obliquity_correction(t))
    longitude = _radians(_geom_mean_longitude(t))
    anomaly = _radians(_geom_mean_anomaly(t))
    eccentricity = _orbit_eccentricity(t)
    y = math.tan(obliquity / 2.0) ** 2

    result = (
        y * math.sin(2.0 * longitude)
        - 2.0 * eccentricity * math.sin(anomaly)
        + 4.0 * eccentricity * y * math.sin(anomaly) * math.cos(2.0 * longitude)
        - 0.5 * y * y * math.sin(4.0 * longitude)
        - 1.25 * eccentricity * eccentricity * math.sin(2.0 * anomaly)
    )
    return math.degrees(result) * 4.0


def solar_position(moment: datetime, latitude: float, longitude: float) -> SolarPosition:
    if moment.tzinfo is None or moment.utcoffset() is None:
        raise ValueError("moment must include a UTC offset")
    if not -90.0 <= latitude <= 90.0:
        raise ValueError("latitude must be between -90 and 90 degrees")
    if not -180.0 <= longitude <= 180.0:
        raise ValueError("longitude must be between -180 and 180 degrees")

    moment_utc = moment.astimezone(timezone.utc)
    t = _julian_century(moment_utc)
    declination = _declination(t)
    equation_of_time = _equation_of_time(t)

    utc_minutes = (
        moment_utc.hour * 60.0
        + moment_utc.minute
        + (moment_utc.second + moment_utc.microsecond / 1_000_000.0) / 60.0
    )
    true_solar_time = (utc_minutes + equation_of_time + 4.0 * longitude) % 1440.0
    hour_angle = math.radians(true_solar_time / 4.0 - 180.0)
    latitude_rad = math.radians(latitude)

    cos_zenith = (
        math.sin(latitude_rad) * math.sin(declination)
        + math.cos(latitude_rad) * math.cos(declination) * math.cos(hour_angle)
    )
    zenith = math.acos(max(-1.0, min(1.0, cos_zenith)))

    east = -math.cos(declination) * math.sin(hour_angle)
    north = (
        math.cos(latitude_rad) * math.sin(declination)
        - math.sin(latitude_rad) * math.cos(declination) * math.cos(hour_angle)
    )
    azimuth = math.degrees(math.atan2(east, north)) % 360.0

    return SolarPosition(azimuth=azimuth, elevation=90.0 - math.degrees(zenith))
