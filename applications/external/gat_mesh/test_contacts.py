"""Verify node actions without sending anything to hardware."""

import subprocess
import tempfile
from pathlib import Path
from meshtastic.protobuf import admin_pb2, mesh_pb2, portnums_pb2

with tempfile.TemporaryDirectory() as tmp:
    exe = Path(tmp) / "contacts"
    subprocess.run(
        ["cc", "-I.", "-x", "c", "-", "-o", str(exe)],
        check=True,
        input=b"""
#include "mesh_proto.h"
#include <stdio.h>
#include <assert.h>
int main(void) {
    Radio r={0}; int b; uint8_t out[40];
    while((b=getchar())!=EOF) feed(&r,b);
    assert(r.count==2 && r.ready && r.self==12345);
    assert(contact(&r,0xf0123456)->favorite && !contact(&r,12)->favorite);
    assert(!manage_node(&r,out,1,BROADCAST,RemoveNode));
    assert(!manage_node(&r,out,1,r.self,RemoveNode));
    assert(!manage_node(&r,out,1,42,RemoveNode));
    for(int i=0;i<2;i++) for(int op=38;op<=40;op++) {
        size_t n=manage_node(&r,out,777,r.nodes[i].id,op);
        fwrite(out,1,n,stdout);
    }
    r.ready=false;
    assert(!manage_node(&r,out,1,12,RemoveNode));
    r.refresh=true;
    decode(&r,(Slice){(const uint8_t[]){26,3,8,185,96},5});
    assert(!r.refresh && !r.count && r.self==12345);
}""",
    )

    def frame(data):
        raw = data.SerializeToString()
        return b"\x94\xc3" + len(raw).to_bytes(2, "big") + raw

    feed = frame(mesh_pb2.FromRadio(my_info=mesh_pb2.MyNodeInfo(my_node_num=12345)))
    peers = [12, 0xF0123456]
    for peer in peers:
        node = mesh_pb2.NodeInfo(num=peer, is_favorite=peer != 12)
        feed += frame(mesh_pb2.FromRadio(node_info=node))
    feed += frame(mesh_pb2.FromRadio(config_complete_id=1))
    data = subprocess.check_output([str(exe)], input=feed)
    for peer in peers:
        for action in [
            "remove_by_nodenum",
            "set_favorite_node",
            "remove_favorite_node",
        ]:
            assert data[:2] == b"\x94\xc3"
            end = 4 + int.from_bytes(data[2:4], "big")
            packet = mesh_pb2.ToRadio.FromString(data[4:end]).packet
            assert (
                packet.to == 12345 and packet.decoded.portnum == portnums_pb2.ADMIN_APP
            )
            assert admin_pb2.AdminMessage.FromString(
                packet.decoded.payload
            ) == admin_pb2.AdminMessage(**{action: peer})
            data = data[end:]
    assert not data
    print("PASS: contact sync, 6 admin frames, invalid targets, offline guard")
