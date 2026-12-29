import subprocess, tempfile
from pathlib import Path
from meshtastic.protobuf import admin_pb2, mesh_pb2, portnums_pb2

with tempfile.TemporaryDirectory() as tmp:
    exe = Path(tmp) / "alerts"
    subprocess.run(
        ["cc", "-I.", "-x", "c", "-", "-o", str(exe)],
        check=True,
        input=b"""
#include "mesh_proto.h"
#include <stdio.h>
#include <assert.h>
int main(void) {
    Radio r={0}; int b; uint8_t out[132];
    while((b=getchar())!=EOF) feed(&r,b);
    assert(r.ext_valid && r.ext_flags==3);
    assert(!write_external(&r,out,1,7));
    r.ready=true; r.self=BROADCAST; assert(!write_external(&r,out,1,7));
    r.self=12345;
    for(int i=0;i<8;i++) {
        size_t n=write_external(&r,out,123,i);
        fwrite(out,1,n,stdout);
    }
}""",
    )
    data = mesh_pb2.FromRadio()
    ext = data.moduleConfig.external_notification
    ext.enabled = ext.alert_message = ext.active = ext.use_pwm = True
    ext.output, ext.output_buzzer, ext.output_ms, ext.nag_timeout = 36, 33, 1000, 12
    ext.alert_bell = True
    raw = data.SerializeToString()
    frames = subprocess.check_output(
        [str(exe)], input=b"\x94\xc3" + len(raw).to_bytes(2, "big") + raw
    )
    for i in range(8):
        assert frames[:2] == b"\x94\xc3"
        end = 4 + int.from_bytes(frames[2:4], "big")
        packet = mesh_pb2.ToRadio.FromString(frames[4:end]).packet
        assert packet.to == 12345 and packet.decoded.portnum == portnums_pb2.ADMIN_APP
        config = admin_pb2.AdminMessage.FromString(
            packet.decoded.payload
        ).set_module_config
        ext.enabled, ext.alert_message, ext.alert_message_buzzer = [
            bool(i & bit) for bit in (1, 2, 4)
        ]
        assert config == data.moduleConfig
        frames = frames[end:]
    assert not frames
    print("PASS: 8 notification combinations, local target and preserved options")
