"""Connect two local melonDS cores over their libretro packet callbacks."""
from contextlib import contextmanager
from pathlib import Path
import ctypes
from copy import deepcopy
from jouer_pc import ROOT, lr
from carte_ds import configure, PACK
from libretro.api.netpacket import retro_netpacket_send_t,retro_netpacket_poll_receive_t
from libretro.drivers.user.default import DefaultUserDriver

class Network(lr.Session):
    net=None
    def _set_netpacket_interface(self, interface):
        if interface: self.net=deepcopy(interface[0])
        return True


@contextmanager
def connected(pipe,i,controls,local=True):
    core=next((ROOT/".local/melon").rglob("melondsds_libretro.dll"))
    config=configure(lr,core,PACK.read_bytes() if local and PACK.is_file() else None)
    config["options"].variables[b"melonds_mac_address_mode"]=b"from-username"
    config["options"].variables[b"melonds_network_mode"]=b"disabled"
    config["options"].variables[b"melonds_jit_enable"]=b"disabled"
    rom=Path(config["path"].system_dir.decode())/"AoE1DS.nds"
    rom.write_bytes((ROOT/"AoE1DS.nds").read_bytes())
    with Network(str(core),str(rom),**config,user=DefaultUserDriver('AoE1DS'+str(i)),
                 input=lr.IterableInputDriver(controls.frames()),video=lr.ArrayVideoDriver) as s:
        assert s.net
        counts=[0,0]
        def send(flags,buf,length,player,*etc):
            if length and player in (1-i,65535):
                try:
                    pipe.send_bytes(ctypes.string_at(buf,length)); counts[0]+=1
                except OSError: pass
        def poll():
            try:
                while pipe.poll():
                    buf=pipe.recv_bytes()
                    block=ctypes.create_string_buffer(buf)
                    s.net.receive(ctypes.addressof(block),len(buf),1-i)
                    counts[1]+=1
            except (OSError, EOFError): pass
        sf=retro_netpacket_send_t(send)
        pf=retro_netpacket_poll_receive_t(poll)
        s.net.start(i,sf,pf)
        if not i and s.net.connected: assert s.net.connected(1)
        try:
            yield s,poll,counts
        finally:
            if s.net.stop: s.net.stop()
