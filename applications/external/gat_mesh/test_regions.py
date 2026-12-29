"""Exercise region filtering and inspect the actual local AdminMessage with Meshtastic protobufs."""

import os
import subprocess
import tempfile
from pathlib import Path
from meshtastic.protobuf import admin_pb2, config_pb2, mesh_pb2

root = Path(__file__).resolve().parent
source = r"""
#include "mesh_proto.h"
#include <assert.h>
#include <stdio.h>
#define SIZE(a) (sizeof(a)/sizeof((a)[0]))
int main(void) {
    Radio r = {.self=1234,.ready=true};
    uint8_t buf[192], out[256];
    size_t n = fread(buf,1,sizeof(buf),stdin);
    read_lora(&r,(Slice){buf,n});
    assert(r.lora_valid && mt_preset_id(&r)==7);
    assert(mt_regions[0].id==1 && mt_presets[0].id==0);
    bool regions[256]={0}, presets[256]={0};
    for(unsigned i=0;i<SIZE(mt_regions);i++) {
        assert(!regions[mt_regions[i].id]);regions[mt_regions[i].id]=true;
    }
    for(unsigned i=0;i<SIZE(mt_presets);i++) {
        assert(!presets[mt_presets[i].id]);presets[mt_presets[i].id]=true;
    }
    for(unsigned region=0;region<256;region++) for(unsigned preset=0;preset<256;preset++) {
        size_t len=write_profile(&r,out,77,region,preset);
        assert(!!len==mt_allowed(region,preset));
        if(!len)continue;
        assert(regions[region] && presets[preset]);
        assert(len<=sizeof(out) && len==4+out[3]);
        assert(fwrite(out,1,len,stdout)==len);
    }
    assert(!memcmp(buf,r.lora,n));
    assert(!write_profile(&r,out,0,1,0));
    r.ready=false;assert(!write_profile(&r,out,77,1,0));r.ready=true;
    r.self=BROADCAST;assert(!write_profile(&r,out,77,1,0));
    r.self=0;assert(!write_profile(&r,out,77,1,0));r.self=1234;
    r.lora_valid=false;assert(!write_profile(&r,out,77,1,0));r.lora_valid=true;
    r.lora[0]=0;assert(!write_profile(&r,out,77,1,0));
}
"""
standard = set(range(1, 13)) | {14} | set(range(16, 27))
common = {0, 1, 3, 4, 5, 6, 7}
expected = {
    (region, mode)
    for region in standard
    for mode in (common if region == 3 else common | {8, 9, 16})
}
expected.update({(29, 10), (29, 11), (32, 12), (32, 13)})
with tempfile.TemporaryDirectory() as tmp:
    flags = ["-fsanitize=address,undefined"] if os.getenv("SANITIZE") else []
    subprocess.run(
        ["cc", *flags, "-I", str(root), "-x", "c", "-", "-o", "test"],
        cwd=tmp,
        input=source.encode(),
        check=True,
    )
    for original_region, tx in [(0, False), (4, True), (4, False)]:
        current = config_pb2.Config.LoRaConfig(
            region=original_region,
            use_preset=False,
            modem_preset=7,
            spread_factor=8,
            bandwidth=125,
            coding_rate=8,
            override_frequency=475.5,
            channel_num=6,
            tx_enabled=tx,
            tx_power=12,
            frequency_offset=0.0125,
            hop_limit=5,
            sx126x_rx_boosted_gain=True,
            ignore_incoming=[456, 678],
        )
        # An unknown 100-byte field forces multi-byte lengths in all nested frames.
        unknown = b"\xc2\x0c\x64" + bytes(range(100))
        data = subprocess.check_output(
            ["./test"], cwd=tmp, input=current.SerializeToString() + unknown
        )
        seen = set()
        while data:
            assert data[:2] == b"\x94\xc3"
            end = int.from_bytes(data[2:4], "big") + 4
            packet = mesh_pb2.ToRadio.FromString(data[4:end]).packet
            data = data[end:]
            assert packet.to == 1234 and packet.id == 77 and packet.decoded.portnum == 6
            cfg = admin_pb2.AdminMessage.FromString(
                packet.decoded.payload
            ).set_config.lora
            assert cfg.use_preset and not cfg.channel_num and not cfg.override_frequency
            assert not cfg.bandwidth and not cfg.spread_factor and not cfg.coding_rate
            assert cfg.tx_enabled == tx and cfg.tx_power == 12 and cfg.hop_limit == 5
            assert (
                cfg.frequency_offset == current.frequency_offset
                and cfg.sx126x_rx_boosted_gain
            )
            assert (
                list(cfg.ignore_incoming) == [456, 678]
                and unknown in cfg.SerializeToString()
            )
            pair = cfg.region, cfg.modem_preset
            assert pair not in seen
            seen.add(pair)
        assert seen == expected
print(
    f"PASS: {len(expected)} region/preset pairs, local admin, auto slot, TX and unknown field preservation"
)
