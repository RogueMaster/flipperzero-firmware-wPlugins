"""Offline Meshtastic owner round trips and configuration-reset wire checks."""

import os
from pathlib import Path
import subprocess
import tempfile

from meshtastic.protobuf import admin_pb2, mesh_pb2, portnums_pb2

root = Path(__file__).resolve().parent
source = r"""
#include <assert.h>
#include "mesh_proto.h"

static void emit(uint8_t *data, size_t n) {
    assert(n > 0 && n < 256);
    assert(fwrite(data, 1, n, stdout) == n);
}

int main(void) {
    Radio r = {.ready=true, .self=0x12345678};
    uint8_t user[256], out[256];
    size_t n = fread(user, 1, sizeof(user), stdin);
    read_owner(&r, (Slice){user, n});
    assert(r.owner_valid && !strcmp(r.long_name,"Old name") && !strcmp(r.short_name,"OLD"));
    emit(out, write_owner(&r, out, 42, "测试测试测试测试", "A123"));
    emit(out, reset_config(&r, out, 43));
    assert(!write_owner(&r,out,1,"测试测试测试测试a","A"));
    assert(!write_owner(&r,out,1,"Good","12345"));
    assert(!write_owner(&r,out,1,"   ","ABC"));
    assert(!write_owner(&r,out,1,"Good",""));
    assert(!write_owner(&r,out,1,"Good","\xc0\x80"));
    assert(!write_owner(&r,out,1,"a\xed\xa0\x80","ok"));
    assert(!write_owner(&r,out,1,"a\xf4\x90\x80\x80","ok"));
    assert(!write_owner(&r,out,1,"a\xe8\x80","ok"));
    assert(!write_owner(&r,out,1,"a\n","ok"));
    assert(!write_owner(&r,out,0,"Good","ok") && !reset_config(&r,out,0));
    #define blocked() assert(!write_owner(&r,out,1,"Good","ok") && !reset_config(&r,out,1))
    r.mc_identity=user; blocked(); r.mc_identity=NULL;
    r.ready=false; blocked(); r.ready=true;
    r.self=BROADCAST; blocked(); r.self=0; blocked(); r.self=1;
    const uint8_t malformed[][4]={{48,2},{72,2},{18,1,'x'},{48,0,48,1},{72,0,72,1},{49}};
    const size_t lens[]={2,2,3,4,4,1};
    for(unsigned i=0;i<6;i++) {
        memcpy(user+n,malformed[i],lens[i]);
        read_owner(&r,(Slice){user,n+lens[i]});
        assert(!r.owner_valid && !*r.short_name && !*r.long_name); blocked();
    }
    read_owner(&r,(Slice){0}); blocked();
    return 0;
}
"""

with tempfile.TemporaryDirectory() as tmp:
    exe = Path(tmp) / "check"
    flags = ["-fsanitize=address,undefined"] if os.getenv("SANITIZE") else []
    subprocess.run(
        ["cc", *flags, "-I", str(root), "-x", "c", "-", "-o", str(exe)],
        input=source.encode(),
        check=True,
    )
    for licensed in (False, True):
        for flag in (None, False, True):
            owner = mesh_pb2.User(
                long_name="Old name",
                short_name="OLD",
                is_licensed=licensed,
                public_key=bytes(range(32)),
            )
            if flag is not None:
                owner.is_unmessagable = flag
            data = subprocess.check_output([str(exe)], input=owner.SerializeToString())
            for packet_id in (42, 43):
                assert data[:2] == b"\x94\xc3"
                end = 4 + int.from_bytes(data[2:4], "big")
                packet = mesh_pb2.ToRadio.FromString(data[4:end]).packet
                data = data[end:]
                assert packet.id == packet_id and packet.to == 0x12345678
                assert packet.decoded.portnum == portnums_pb2.ADMIN_APP
                admin = admin_pb2.AdminMessage.FromString(packet.decoded.payload)
                if packet_id == 42:
                    updated = admin.set_owner
                    assert (
                        updated.long_name == "测试" * 4 and updated.short_name == "A123"
                    )
                    assert updated.is_licensed == licensed and not updated.public_key
                    assert updated.HasField("is_unmessagable") == (flag is not None)
                    assert updated.is_unmessagable == bool(flag)
                else:
                    expected = admin_pb2.AdminMessage(factory_reset_config=1)
                    assert packet.decoded.payload == expected.SerializeToString()
            assert not data
print(
    "PASS: local owner, six flag cases, UTF-8 limits, invalid inputs, config-only reset"
)
