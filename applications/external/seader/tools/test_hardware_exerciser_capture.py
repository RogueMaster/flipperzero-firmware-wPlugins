import unittest
from pathlib import Path
import subprocess
import sys

from tools import hardware_exerciser_capture as capture


class HardwareExerciserCaptureCliTests(unittest.TestCase):
    def setUp(self) -> None:
        self.parser = capture.create_parser()

    def test_direct_cli_starts_without_pyserial(self) -> None:
        script = Path(capture.__file__)
        result = subprocess.run(
            [sys.executable, "-S", str(script), "--help"],
            capture_output=True,
            text=True,
            check=False,
        )
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("usage:", result.stdout)

    def charger_frame(self, body: bytes, status: int = 0) -> bytes:
        payload = b"HX" + bytes([1, capture.OPCODE_CHARGER_SNAPSHOT, status]) + body
        return bytes(12) + payload

    def test_charger_subcommand_builds_an_empty_request(self) -> None:
        args = self.parser.parse_args(["/dev/ttyACM0", "charger"])
        self.assertEqual(
            capture.build_body(args), (capture.OPCODE_CHARGER_SNAPSHOT, b"")
        )

    def test_charger_snapshot_decodes_a_boosting_rail(self) -> None:
        # status 111xxxxx = boost; VBUS good with raw 25 = 5100 mV; battery raw 80 = 3904 mV
        decoded = capture.decode_charger_snapshot(
            self.charger_frame(bytes([1, 0xE0, 80, 78, 0x80 | 25, 1]))
        )
        self.assertTrue(decoded["boosting"])
        self.assertEqual(decoded["vbus_state"], "boost")
        self.assertTrue(decoded["vbus_good"])
        self.assertEqual(decoded["vbus_mv"], 5100)
        self.assertEqual(decoded["battery_mv"], 3904)
        self.assertEqual(decoded["system_mv"], 3864)
        self.assertFalse(decoded["power_good"])

    def test_charger_snapshot_decodes_usb_power(self) -> None:
        decoded = capture.decode_charger_snapshot(
            self.charger_frame(bytes([1, 0x24, 90, 90, 0x80 | 24, 0]))
        )
        self.assertFalse(decoded["boosting"])
        self.assertEqual(decoded["vbus_state"], "usb host")
        self.assertTrue(decoded["power_good"])
        self.assertEqual(decoded["vbus_mv"], 5000)

    def test_charger_snapshot_rejects_a_silent_charger_and_other_frames(self) -> None:
        with self.assertRaises(ValueError):
            capture.decode_charger_snapshot(self.charger_frame(bytes(6)))
        with self.assertRaises(ValueError):
            capture.decode_charger_snapshot(self.charger_frame(bytes(6), status=4))
        with self.assertRaises(ValueError):
            capture.decode_charger_snapshot(bytes(12) + b"HX\x01\x04\x00" + bytes(6))

    def test_legacy_raw_invocation_is_preserved(self) -> None:
        args = self.parser.parse_args(
            ["/dev/ttyACM0", "--opcode", "0x44", "--body-hex", "07"]
        )

        opcode, body = capture.build_body(args)
        self.assertIsNone(args.command)
        self.assertEqual(opcode, capture.OPCODE_GPIO_READ_ANALOG)
        self.assertEqual(body, bytes([0x07]))

    def test_explicit_raw_subcommand_still_works(self) -> None:
        args = self.parser.parse_args(
            ["/dev/ttyACM0", "raw", "--opcode", "0x40", "--body-hex", ""]
        )

        opcode, body = capture.build_body(args)
        self.assertEqual(args.command, "raw")
        self.assertEqual(opcode, capture.OPCODE_GPIO_LIST_PINS)
        self.assertEqual(body, b"")

    def test_gpio_vector_body_is_encoded_in_request_order(self) -> None:
        args = self.parser.parse_args(
            [
                "/dev/ttyACM0",
                "vector",
                "--write",
                "7=1",
                "--write",
                "21=0",
                "--settle-us",
                "300",
                "--sample",
                "7:d",
                "--sample",
                "21:a",
            ]
        )

        opcode, body = capture.build_body(args)
        self.assertEqual(opcode, capture.OPCODE_GPIO_VECTOR)
        self.assertEqual(
            body,
            bytes(
                [
                    0x02,
                    0x07,
                    0x01,
                    0x15,
                    0x00,
                    0x2C,
                    0x01,
                    0x00,
                    0x00,
                    0x02,
                    0x07,
                    capture.GPIO_SAMPLE_KIND["d"],
                    0x15,
                    capture.GPIO_SAMPLE_KIND["a"],
                ]
            ),
        )

    def test_status_and_board_snapshot_commands_have_empty_bodies(self) -> None:
        status_args = self.parser.parse_args(["/dev/ttyACM0", "status"])
        snapshot_args = self.parser.parse_args(["/dev/ttyACM0", "board-snapshot"])

        self.assertEqual(
            capture.build_body(status_args), (capture.OPCODE_GET_STATUS, b"")
        )
        self.assertEqual(
            capture.build_body(snapshot_args), (capture.OPCODE_BOARD_SNAPSHOT, b"")
        )

    def test_uhf_commands_are_encoded(self) -> None:
        power_args = self.parser.parse_args(["/dev/ttyACM0", "uhf-power", "hibernate"])
        probe_args = self.parser.parse_args(["/dev/ttyACM0", "uhf-probe"])
        bridge_args = self.parser.parse_args(["/dev/ttyACM0", "uhf-bridge", "force"])
        no5v_args = self.parser.parse_args(["/dev/ttyACM0", "uhf-no5v-test"])

        self.assertEqual(
            capture.build_body(power_args),
            (capture.OPCODE_UHF_POWER, bytes([capture.UHF_POWER_ACTION["hibernate"]])),
        )
        self.assertEqual(
            capture.build_body(probe_args), (capture.OPCODE_UHF_PROBE, b"")
        )
        self.assertEqual(
            capture.build_body(bridge_args),
            (capture.OPCODE_UHF_BRIDGE, bytes([capture.UHF_BRIDGE_ACTION["force"]])),
        )
        self.assertEqual(
            capture.build_body(no5v_args), (capture.OPCODE_UHF_NO5V_TEST, b"")
        )

    def test_oversized_response_is_rejected_before_payload_read(self) -> None:
        class HeaderOnlyPort:
            def read(self, count):
                if count == 12:
                    return b"\x03\x06\x83" + (4097).to_bytes(4, "little") + bytes(5)
                raise AssertionError("payload read was attempted")

        with self.assertRaisesRegex(ValueError, "exceeds capture limit"):
            capture.read_frame(HeaderOnlyPort())


if __name__ == "__main__":
    unittest.main()
