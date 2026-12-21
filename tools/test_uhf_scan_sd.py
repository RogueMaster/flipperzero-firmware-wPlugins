"""Host gates for SD benchmark decoding and append-count simulation."""

import struct
import unittest

from hardware_exerciser_capture import lrc
from uhf_scan_sd_bench import parse_response
from uhf_scan_sd_sim import BASE_LIMIT, MIXES, simulate


class SdBenchTests(unittest.TestCase):
    def test_response_decodes_both_on_device_phases(self):
        body = bytes([3]) + struct.pack("<Q", 80 * 1024 * 1024)
        body += struct.pack("<5I", 32 * 1024 * 1024, 10000, 4, 16, 40)
        body += struct.pack("<5I", 32 * 1024 * 1024, 2000, 8, 24, 50)
        payload = b"HX\x01\x60\x00" + body
        frame = b"\x03\x06\x83" + struct.pack("<I", len(payload)) + bytes(5) + payload
        frame += bytes([lrc(frame)])
        result = parse_response(frame)
        self.assertEqual(result["free_before_bytes"], 80 * 1024 * 1024)
        self.assertTrue(result["small_4k_append_sync"]["complete"])
        self.assertEqual(result["merge_128k_read_write_sync"]["p99_ms_upper_bound"], 24)
        damaged = bytearray(frame)
        damaged[-1] ^= 1
        with self.assertRaises(ValueError):
            parse_response(bytes(damaged))

    def test_append_oracle_all_mixes_and_slow_cards(self):
        for mix in MIXES:
            for factor in (1, 5, 20):
                with self.subTest(mix=mix, factor=factor):
                    result = simulate(mix, 60, 20, 200, factor, seed=4)
                    self.assertTrue(result["append_count_oracle_ok"])
                    self.assertLessEqual(result["uart_ring_peak_bytes"], 1024)

    def test_tag_limit_ends_scan_with_everything_kept(self):
        result = simulate("dense_unique", 900, 1, 20, 1, seed=4)
        self.assertTrue(result["tag_limit_reached"])
        self.assertTrue(result["append_count_oracle_ok"])
        self.assertLess(result["scan_s"], 900)
        self.assertLessEqual(result["log_bytes"], BASE_LIMIT + 12 * (16 + 64 * 22))

    def test_long_scan_of_few_tags_stays_small(self):
        result = simulate("house", 3600, 20, 1096, 1, seed=4)
        self.assertFalse(result["tag_limit_reached"])
        self.assertTrue(result["append_count_oracle_ok"])
        self.assertLess(result["log_bytes"], 12 * (16 + 64 * 22))

    def test_stop_stays_near_ten_seconds_at_measured_card_speed(self):
        # 32 ms and 1096 ms are the median device benchmark figures for the bench card.
        for mix in MIXES:
            with self.subTest(mix=mix):
                result = simulate(mix, 900, 32, 1096, 1, seed=4)
                self.assertLessEqual(result["organize_s_estimate"], 11)


if __name__ == "__main__":
    unittest.main()
