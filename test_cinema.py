"""Verify the DS decoder, original audio, completion and skip on disposable SDs."""
import hashlib
import json
import logging
import struct
from PIL import ImageChops
from jouer_pc import ROOT, Controls, lr, picture
from carte_ds import configure, PACK

core=next((ROOT/".local/melon").rglob("melondsds_libretro.dll"))
rom=ROOT/"AoE1DS.nds"
results=ROOT/"results"/"local"
results.mkdir(exist_ok=True,parents=True)
report={"rom_sha256":hashlib.sha256(rom.read_bytes()).hexdigest(),"checks":[]}
logging.disable(logging.INFO)

def check(label,test):
    assert test,label
    report["checks"].append(label)
    print("OK",label,flush=True)

def distance(a,b):
    histogram=ImageChops.difference(a,b).histogram()
    return sum(i*n for i,n in enumerate(histogram))


def motion(frames):
    return sum(distance(a,b) for a,b in zip(frames,frames[1:]))


def check_order(sequence):
    # Independently compare actual DS presentation to the known bad IV41
    # order. A count of rendered frames alone cannot catch backward jumps.
    assert len(sequence)==181*15,len(sequence)
    # At seconds 6 and 8 the scenery moves right by about 6 DS pixels per
    # picture. Compare both shift directions on the quarter-size samples.
    left=(0,0,62,32)
    right=(2,0,64,32)
    reversals=0
    for second in (6,8):
        start=second*15-30
        pan=sequence[start:start+15]
        for a,b in zip(pan,pan[1:]):
            if distance(a.crop(left),b.crop(right))>=distance(a.crop(right),b.crop(left)):
                reversals+=1
    check("aucun retour en arriere sur les deux travellings",reversals==0)
    report["pan_reversals"]=reversals
    normal=rotated=improved=0
    for k in range(0,len(sequence),15):
        group=sequence[k:k+15]
        a=motion(group)
        group[3],group[6],group[9],group[12]=group[6],group[9],group[12],group[3]
        b=motion(group)
        normal+=a
        rotated+=b
        improved+=a<b
    check("mouvement en ordre chronologique sur la DS",normal*1.2<rotated and improved>=170)
    report.update(seconds_checked=len(sequence)//15,seconds_smoother=improved,
                  relative_motion=round(normal/rotated,3))


def opening(skip):
    controls=Controls()
    with lr.Session(str(core),str(rom),**configure(lr,core,PACK.read_bytes(),movie=True),
        input=lr.IterableInputDriver(controls.frames()),video=lr.ArrayVideoDriver) as s:
        for i in range(120):
            s.run()
        ram=s.core.get_memory(2)
        base=bytes(ram).find(b'RIVS\1\0\0\0')
        def read(k):return struct.unpack_from("<I",ram,base+k)[0]
        check("lecture de la video",base>=0 and read(548)==7)
        if skip:
            controls.point=(125,152)
            for i in range(15): s.run()
            controls.point=None
            for i in range(200):s.run()
            check("passage au menu sans lancer de partie",read(548)==1 and 0<read(824)<2752)
            controls.button("x")
            for i in range(30):s.run()
            check("village avec les graphismes du CD",read(548)==0 and read(532) and read(712))
        else:
            samples=[]
            peaks=[]
            sequence=[]
            previous=read(824)
            changed=-1
            for n in range(12500):
                s.run()
                index=read(824)-1
                if index+1!=previous:
                    changed=n
                    previous=index+1
                # Wait until the updated top buffer has reached the LCD.
                if n==changed+2 and 30<=index<2745:
                    assert index==30+len(sequence)
                    sequence.append(picture(s.video).crop((0,32,256,160)).getchannel("G").reduce(4))
                if n%60==0:
                    peaks.append(max(map(abs,s.audio.buffer),default=0))
                    del s.audio.buffer[:]
                if n in (410,1820,4400,7700,9990):
                    frame=picture(s.video)
                    frame.save(results/("intro_"+str(n)+".png"))
                    samples.append(frame.crop((0,0,256,192)).tobytes())
                if read(548)!=7:break
            for i in range(240):s.run()
            print("FMV",n,read(824),read(828),max(peaks),flush=True)
            check("retour automatique au menu",read(548)==1 and read(824)==2752)
            check("cinq images distinctes",len(set(samples))==5)
            check("audio actif sur la duree",sum(p>120 for p in peaks)>120)
            check("plus de 99 pour cent des images",read(828)>=2725)
            check_order(sequence)
            report.update(decoded=read(828),peak=max(peaks),duration_vblanks=n+120)
        del ram

def resume_after_intro():
    from tempfile import TemporaryDirectory
    from pathlib import Path
    from types import SimpleNamespace
    from unittest.mock import patch
    from carte_ds import load_slots, persist_snapshot
    from jouer_pc import Player
    def wait(n):
        for _ in range(n): session.run()
    def press(key,n=40):
        controls.button(key)
        wait(n)
    with TemporaryDirectory() as folder:
        controls=Controls()
        with lr.Session(str(core),str(rom),**configure(lr,core,PACK.read_bytes(),{}),
                        input=lr.IterableInputDriver(controls.frames()),video=lr.ArrayVideoDriver) as session:
            wait(200)
            press("x",100)
            press("start")
            press("r",90)
            ram=session.core.get_memory(2)
            offset=bytes(ram).find(b'RIVS\1\0\0\0')
            assert offset>0
            assert persist_snapshot(ram,offset,Path(folder))==1
            del ram
        controls=Controls()
        cfg=configure(lr,core,PACK.read_bytes(),load_slots(Path(folder)),movie=True)
        with lr.Session(str(core),str(rom),**cfg,input=lr.IterableInputDriver(controls.frames()),
                        video=lr.ArrayVideoDriver) as session, patch("jouer_pc.persist_snapshot") as writer:
            panel=SimpleNamespace(session=session,serial=None,base=-1,status=None,skin=False,
                                  heading=SimpleNamespace(configure=lambda **kw:None),
                                  guidance=lambda state:None,poll=None)
            wait(170)
            Player.read_panel(panel)
            assert panel.status[1]==7
            press("start",190)
            Player.read_panel(panel)
            check("sauvegarde reconnue apres le film sans reecriture",
                  panel.serial==1 and panel.status[1]==1 and not writer.called)
            press("r",90)
            Player.read_panel(panel)
            check("reprise depuis le menu apres le film",panel.status[1]==0 and not writer.called)


def save_worker(pipe):
    resume_after_intro()
    pipe.send(report["checks"])
    pipe.close()


if __name__=="__main__":
    # Isolate the save/reboot pair from the movie pair. The Windows core
    # retains process-wide callback state across consecutive sessions.
    import multiprocessing as mp
    reader,writer=mp.Pipe(duplex=False)
    worker=mp.Process(target=save_worker,args=(writer,))
    worker.start()
    writer.close()
    worker.join(90)
    if worker.is_alive():
        worker.terminate()
        worker.join()
    if worker.exitcode:
        raise RuntimeError("Échec du test de reprise après la vidéo.")
    report["checks"].extend(reader.recv())
    reader.close()
    opening(True)
    opening(False)
    (results/"intro.json").write_text(json.dumps(report,indent=2)+"\n")
