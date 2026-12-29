"""Host-side interoperability test. No device or RF traffic."""

import tempfile
import os
import subprocess
from pathlib import Path
from meshtastic.protobuf import mesh_pb2 as p
from meshtastic.protobuf import admin_pb2 as admin


def frame(msg):
    b = msg.SerializeToString()
    return bytes([148, 195]) + len(b).to_bytes(2, "big") + b


msg = p.FromRadio()
setattr(msg.packet, "from", 300)
msg.packet.to = 200
msg.packet.id = 7
msg.packet.decoded.portnum = 1
msg.packet.decoded.payload = b"test123"
data = b"\x94" + frame(p.FromRadio(my_info=p.MyNodeInfo(my_node_num=200)))
data += frame(
    p.FromRadio(
        node_info=p.NodeInfo(
            num=300, user=p.User(long_name="Other", short_name="OT"), channel=2
        )
    )
)
for slot, role, name in [
    (0, 1, "Main"),
    (3, 2, "Local"),
    (4, 2, "Old"),
    (4, 0, ""),
    (8, 2, "Outside"),
]:
    ch = p.FromRadio()
    ch.channel.index = slot
    ch.channel.role = role
    ch.channel.settings.name = name
    data += frame(ch)
data += frame(p.FromRadio(config_complete_id=1)) + frame(msg) * 2
data += frame(p.FromRadio(queueStatus=p.QueueStatus(mesh_packet_id=99)))


def receipt(src, request, code=0, dest=200):
    radio = p.FromRadio()
    setattr(radio.packet, "from", src)
    radio.packet.to = dest
    radio.packet.decoded.portnum = 5
    radio.packet.decoded.request_id = request
    radio.packet.decoded.payload = p.Routing(error_reason=code).SerializeToString()
    return frame(radio)


events = [
    (receipt(301, 99), "Accepted"),
    (receipt(300, 99, dest=201), "Accepted"),
    (receipt(200, 99, 5), "NoAck"),
    (receipt(200, 99), "Relayed"),
    (receipt(300, 99), "Ack"),
    (frame(p.FromRadio(queueStatus=p.QueueStatus(mesh_packet_id=99))), "Ack"),
]
src = """#include "mesh_proto.h"
#include <assert.h>
int main(void) {
    Radio r={0};
    record_msg(&r,300,99,true,Submitted,(Slice){0});
    int c;
    while((c=getchar())!=EOF) feed(&r,c);
    assert(r.ready && r.count==1 && r.nodes[0].channel==2);
    assert(r.configured_channels==9 && !strcmp(r.mt_names[3],"Local") && !r.mt_names[4][0]);
    assert(!strcmp(r.nodes[0].name,"Other"));
    assert(!strcmp(r.nodes[0].short_name,"OT"));
    assert(r.total==2 && !strcmp(recent(&r,0)->text,"test123"));
    assert(recent(&r,1)->status==Accepted);
    EVENTS
    record_msg(&r,BROADCAST,100,false,Submitted,(Slice){0});
    recent(&r,0)->sent_at=UINT32_MAX-5;
    assert(expire_messages(&r,2,8,90) && recent(&r,0)->status==Unknown);
    update_msg(&r,100,Accepted,0);
    assert(expire_messages(&r,84,8,90) && recent(&r,0)->status==NoAck);
    RELAY_FRAME
    assert(recent(&r,0)->status==Relayed);
    REBOOT_FRAME
    assert(r.rebooted && !r.ready && r.refresh && r.total==3);
    r.rebooted=false;
    RESYNC_FRAME
    assert(r.ready && !r.refresh && r.total==3);
    assert(!r.configured_channels && !r.mt_names[3][0]);
    uint8_t buf[132];char s[101];memset(s,'x',100);s[100]=0;
    for(int i=0;i<2;i++) {
        size_t n=encode(buf,i?BROADCAST:300,123,i?0:2,s);
        fwrite(buf,1,n,stdout);
    }
}"""


def inject(raw):
    return "for(size_t j=0;j<%d;j++) feed(&r,((uint8_t[]){%s})[j]);" % (
        len(raw),
        ",".join(map(str, raw)),
    )


src = src.replace(
    "EVENTS",
    "\n".join(
        inject(raw) + "assert(recent(&r,1)->status==%s);" % state
        for raw, state in events
    ),
)
src = src.replace("RELAY_FRAME", inject(receipt(200, 100)))
src = src.replace("REBOOT_FRAME", inject(frame(p.FromRadio(rebooted=True))))
src = src.replace(
    "RESYNC_FRAME",
    inject(
        frame(p.FromRadio(my_info=p.MyNodeInfo(my_node_num=200)))
        + frame(p.FromRadio(config_complete_id=1))
    ),
)
with tempfile.TemporaryDirectory() as t:
    subprocess.run(
        [
            "cc",
            "-I",
            str(Path(__file__).resolve().parent),
            "-x",
            "c",
            "-",
            "-o",
            t + "/test",
        ],
        input=src.encode(),
        check=True,
    )
    out = subprocess.check_output([t + "/test"], input=data)
    for i in range(2):
        n = out[3]
        pkt = p.ToRadio.FromString(out[4 : 4 + n]).packet
        out = out[n + 4 :]
        assert pkt.to == [300, 0xFFFFFFFF][i] and pkt.want_ack
        assert pkt.id == 123 and pkt.decoded.payload == b"x" * 100
        assert pkt.channel == [2, 0][i] and pkt.decoded.portnum == 1
    assert not out
    print("PASS")

# Read a full config burst and decode local set_config using independent protobuf bindings.
radio = p.FromRadio()
cfg = radio.config.lora
cfg.region = 1
cfg.use_preset = True
cfg.modem_preset = 4
cfg.coding_rate = 7
cfg.override_frequency = 915.1253
cfg.frequency_offset = -0.5
cfg.tx_power = -3
cfg.tx_enabled = True
cfg.channel_num = 21
cfg.hop_limit = 3
cfg.ignore_incoming.extend([1, 42])
unknown = b"\xca\x0c\x64" + bytes(range(100))
cfg.MergeFromString(unknown)
burst = (
    frame(p.FromRadio(my_info=p.MyNodeInfo(my_node_num=200)))
    + frame(radio)
    + frame(p.FromRadio(config_complete_id=1))
)
src = """#include "mesh_proto.h"
#include <assert.h>
int main(void) {
    Radio r={0}; uint8_t out[256]; int c;
    while ((c=getchar())!=EOF) feed(&r,c);
    assert(r.ready && r.lora_valid && r.region==1 && r.preset && r.freq_khz==915125);
    assert(r.bw_hz==250000 && r.sf==9 && r.cr==7);
    assert(!write_lora(&r,out,0,0,250000,9,7));
    assert(!write_lora(&r,out,1,0,999,9,7));
    assert(!write_lora(&r,out,1,0,250000,13,7));
    assert(!write_lora(&r,out,1,999999,250000,9,7));
    r.ready=false; assert(!write_lora_preset(&r,out,1,0)); r.ready=true;
    r.self=BROADCAST; assert(!write_lora_preset(&r,out,1,0)); r.self=200;
    size_t n=write_lora(&r,out,123,915500,r.bw_hz,r.sf,r.cr); fwrite(out,1,n,stdout);
    n=write_lora(&r,out,123,915125,500000,10,8); fwrite(out,1,n,stdout);
    Slice packet=field((Slice){out+4,n-4},10).bytes;
    Slice a=field(field(packet,34).bytes,18).bytes;
    read_lora(&r,field(field(a,274).bytes,50).bytes);
    assert(r.lora_valid && !r.preset && r.bw_hz==500000 && r.sf==10 && r.cr==8);
    uint32_t bw; uint8_t sf,cr;
    assert(lora_preset_values(&r,&bw,&sf,&cr) && bw==250000 && sf==9 && cr==5);
    n=write_lora_preset(&r,out,123,0); fwrite(out,1,n,stdout);
    for(unsigned i=0;i<17;i++) {
        uint8_t v[]={8,1,16,i}; read_lora(&r,(Slice){v,sizeof(v)});
        assert(r.lora_valid); printf("%u %u %u\\n",r.bw_hz,r.sf,r.cr);
    }
    read_lora(&r,(Slice){(uint8_t[]){24,62,32,7,40,6},6});
    assert(r.lora_valid && r.bw_hz==62500);
    read_lora(&r,(Slice){(uint8_t[]){8,1,117,0},4});
    assert(!r.lora_valid && !write_lora_preset(&r,out,1,0));
    read_lora(&r,(Slice){(uint8_t[193]){0},193}); assert(!r.lora_valid);
}"""
with tempfile.TemporaryDirectory() as t:
    flags = ["-fsanitize=address,undefined"] if os.getenv("SANITIZE") else []
    subprocess.run(
        [
            "cc",
            *flags,
            "-I",
            str(Path(__file__).resolve().parent),
            "-x",
            "c",
            "-",
            "-o",
            t + "/test",
        ],
        input=src.encode(),
        check=True,
    )
    out = subprocess.check_output([t + "/test"], input=burst)
    for i in range(3):
        assert out[:2] == b"\x94\xc3"
        n = int.from_bytes(out[2:4], "big")
        pkt = p.ToRadio.FromString(out[4 : 4 + n]).packet
        out = out[n + 4 :]
        assert pkt.to == 200 and pkt.id == 123 and pkt.decoded.portnum == 6
        result = admin.AdminMessage.FromString(pkt.decoded.payload).set_config.lora
        expected = type(cfg)()
        expected.CopyFrom(cfg)
        if i == 0:
            expected.override_frequency = 915.5
        elif i == 1:
            expected.use_preset = False
            expected.bandwidth, expected.spread_factor, expected.coding_rate = (
                500,
                10,
                8,
            )
        else:
            expected.coding_rate = expected.override_frequency = 0
        assert result == expected and unknown in result.SerializeToString()
    assert [tuple(map(int, row.split())) for row in out.splitlines()] == [
        (250000, 11, 5),
        (125000, 12, 8),
        (250000, 11, 5),
        (250000, 10, 5),
        (250000, 9, 5),
        (250000, 8, 5),
        (250000, 7, 5),
        (125000, 11, 8),
        (500000, 7, 5),
        (500000, 11, 8),
        (125000, 9, 5),
        (125000, 10, 5),
        (62500, 7, 6),
        (62500, 8, 6),
        (15600, 7, 5),
        (15600, 8, 6),
        (500000, 9, 5),
    ]
    print(
        "PASS: 17 MT preset IDs, local LoRa set_config, custom, restore, Auto, unknown field retention, guards"
    )
