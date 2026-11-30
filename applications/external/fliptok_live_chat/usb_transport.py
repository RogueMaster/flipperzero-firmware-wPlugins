"""FlipTok's second USB CDC port. The first port remains the Flipper CLI."""

import time


def encode_frame(packet):
    if len(packet) != 83 or packet[0] > 3:
        raise ValueError("Invalid FlipTok packet")
    return b"FT:" + packet.hex().encode("ascii") + b"\n"


class USBTransport:
    def __init__(self, port):
        self.port = port
        self.serial = None

    def connect(self):
        import serial

        self.close()
        self.serial = serial.Serial(self.port, 115200, timeout=0.2, write_timeout=2)
        try:
            self.serial.reset_input_buffer()
            self._exchange(b"\nFT?\n")
        except Exception:
            self.close()
            raise

    def _exchange(self, frame):
        if self.serial.write(frame) != len(frame):
            raise OSError("Niepełny zapis USB")
        deadline = time.monotonic() + 2
        reply = bytearray()
        while time.monotonic() < deadline:
            byte = self.serial.read(1)
            if byte == b"\n":
                if bytes(reply).strip() == b"FTOK":
                    return
                reply.clear()
            elif byte:
                reply.extend(byte)
                if len(reply) > 256:
                    reply.clear()
        raise OSError(
            "Brak odpowiedzi FlipTok. Wybierz USB w aplikacji i port COM Flippera."
        )

    def send(self, packet):
        self._exchange(encode_frame(packet))

    def ping(self):
        self._exchange(b"FT?\n")

    def close(self):
        if self.serial is not None:
            self.serial.close()
            self.serial = None
