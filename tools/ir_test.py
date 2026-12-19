import asyncio
import sys
import time

from ble_ota import BleakClient, find_device

IR = "00010203-0405-0607-0809-0a0b0c0d3012"


async def main():
    if len(sys.argv) != 2:
        sys.exit("usage: ir_test.py <hex frame>")
    device = await find_device("ZHZ38_")
    async with BleakClient(device) as client:
        start = time.monotonic()
        await client.write_gatt_char(IR, bytes.fromhex(sys.argv[1]), response=True)
        if await client.read_gatt_char(IR) != b"\x01":
            sys.exit("IR command rejected")
    print(f"write to disconnect: {time.monotonic()-start:.3f}s")


if __name__ == "__main__":
    asyncio.run(asyncio.wait_for(main(), 50))
