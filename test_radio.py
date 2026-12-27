"""Exercise the actual DS ROM over the two emulated Wi-Fi radios.
The libretro packet callbacks only forward to a local process pipe."""
import multiprocessing as mp
import logging
import os
import struct
import time
from jouer_pc import ROOT, Controls, picture
from liaison_pc import connected


def run_peer(pipe,i,done,report):
    logging.disable(logging.INFO)
    controls=Controls()
    with connected(pipe,i,controls,not os.getenv("RIVES_TEST_STD")) as (s,poll,counts):
        for n in range(310):
            poll()
            s.run()
        ram=s.core.get_memory(2)
        offset=bytes(ram).find(b'RIVS\1\0\0\0')
        assert offset>0
        def word(k): return struct.unpack_from("<I",ram,offset+k)[0]
        prev=-1
        start=time.perf_counter()
        sent=False
        end_frames=0
        for n in range(16500):
            status=word(812)
            scene=word(548)
            tick=word(556)
            if n%900==0 or status!=prev:
                print(i,n,'scene',scene,'radio',status,word(816),counts,flush=True)
                prev=status
            if status>5: raise AssertionError((i,n,scene,status))
            if scene in (3,4):
                end_frames+=1
            # The panel and the terrain are swapped on separate VBlanks.
            if end_frames>=18 and not sent:
                picture(s.video).save(ROOT/"results"/"local"/f"wifi_fin{i}.png")
                report.put((i,scene,tick,word(576),word(580),word(32),list(counts)))
                sent=True
            if done.is_set(): break
            if n==10:controls.button('b')
            if n==(180 if i else 50):controls.button('x' if i else 'a')
            controls.point=None
            if scene==0 and word(804):
                if 25<=tick<31:controls.point=(128,86)
                if 45<=tick<50:controls.held={'a'}
                elif i and 61<=tick<66:controls.held={'l'}
                elif not i and 78<=tick<84:controls.held={'l'}
                elif not i and 150<=tick<156:controls.held={'x'}
                elif not i and 175<=tick<181:
                    controls.held={'l'}
                    controls.point=(12,95)
                elif not i and 220<=tick<226:controls.held={'b'}
                elif i and 780<=tick<786:controls.held={'x'}
                elif i and 820<=tick<826:controls.held={'r'}
                elif i and 935<=tick<941:controls.held={'y'}
                else: controls.held=set()
                if 78<=tick<84:controls.point=(208,120) if i else (128,40)
                if tick==105:
                    assert word(492)>0 and word(496)==450 and word(788)==(9 if i else 3)
                if tick==200:
                    assert word(16)==(0 if i else 3) and word(20)>=3
                if tick==800:
                    assert word(16)==(3 if i else 0) and word(800)>0
                if tick==1400:
                    assert word(504 if i else 500)>(250 if i else 500)
                if tick in (105,200,1050):
                    picture(s.video).save(ROOT/"results"/"local"/f"wifi{tick}_{i}.png")
            poll()
            s.run()
            del s.audio.buffer[:]
            wait=start+n/60-time.perf_counter()
            if wait>0:time.sleep(min(.012,wait))
        del ram
    pipe.close()

def main():
    import hashlib,json,time
    from queue import Empty
    (ROOT/"results"/"local").mkdir(parents=True,exist_ok=True)
    pipes=mp.Pipe()
    done=mp.Event()
    report=mp.Queue()
    peers=[mp.Process(target=run_peer,args=(p,i,done,report)) for i,p in enumerate(pipes)]
    for p in peers:p.start()
    for p in pipes:p.close()
    states=[]
    start=time.monotonic()
    try:
        while len(states)<2:
            try:states.append(report.get(timeout=1))
            except Empty:
                if any(not p.is_alive() for p in peers) or time.monotonic()-start>360:
                    raise RuntimeError("Partie interrompue "+str([p.exitcode for p in peers]))
        h,g=sorted(states)
        print(h,g,flush=True)
        assert h[1]+g[1]==7 and h[2]==g[2] and h[3:5]==g[3:5][::-1]
        assert h[1]==4 and h[3]==0 and h[4]>0 and min(h[5],g[5])>=96
        assert min(h[6]+g[6])>100
        out={"rom_sha256":hashlib.sha256((ROOT/"AoE1DS.nds").read_bytes()).hexdigest(),
             "checks":["deux radios melonDS","creation et association","recrutement et ralliement",
                       "repli par L + stylet","deux livraisons","issue opposee","duree identique",
                       "forums concordants","victoire militaire de l'invite","marge memoire sur les deux DS"],
             "ticks":h[2],"host_result":h[1],"guest_result":g[1],"host_packets":h[6],"guest_packets":g[6],
             "free_kib":[h[5],g[5]]}
        (ROOT/"results"/"local"/"radio.json").write_text(json.dumps(out,indent=2)+"\n")
    finally:
        done.set()
        for p in peers:
            p.join(3)
            if p.is_alive():p.terminate();p.join()
if __name__=="__main__":main()
