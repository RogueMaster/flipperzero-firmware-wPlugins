import unittest
from unittest.mock import Mock
from usb_transport import USBTransport, encode_frame


class USBProtocolTests(unittest.TestCase):
    def test_payload_is_one_complete_ascii_line(self):
        packet = bytes([0]) + bytes(range(82))
        frame = encode_frame(packet)
        self.assertEqual(frame.count(b'\n'), 1)
        self.assertEqual(bytes.fromhex(frame[3:-1].decode()), packet)

    def test_bad_size_or_unknown_type_is_rejected(self):
        for packet in (b'', bytes(82), bytes(84), bytes([4]) + bytes(82)):
            with self.subTest(length=len(packet)), self.assertRaises(ValueError):
                encode_frame(packet)

    def test_ack_is_read_across_individual_bytes_and_noise(self):
        transport = USBTransport('TEST')
        transport.serial = Mock()
        transport.serial.write.side_effect = lambda data: len(data)
        transport.serial.read.side_effect = [bytes([b]) for b in b'noise\nFTOK\n']
        transport.send(bytes(83))
        transport.serial.write.assert_called_once_with(encode_frame(bytes(83)))

    def test_short_write_is_not_counted_as_success(self):
        transport = USBTransport('TEST')
        transport.serial = Mock()
        transport.serial.write.return_value = 1
        with self.assertRaises(OSError):
            transport.send(bytes(83))
        transport.serial.read.assert_not_called()


if __name__ == '__main__':
    unittest.main()
