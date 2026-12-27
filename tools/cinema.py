"""Convert only GAME/AVI/INTRO.AVI from the owner's CD to a DS stream.
Independent 4x4 RGB555 blocks, 1024 signed mono samples per picture.
No external assets and no intermediate media files."""
from pathlib import Path
import struct
import subprocess
import numpy as np
from importer import cd_files


def presentation_order(pixels):
    """Map display time to decoded picture for the base Gold IV41 intro."""
    # In each complete second the first AVI packet contains both I0 and P3.
    # Some decoders return P6, P9, P12 at slots 3, 6, 9 and finally flush P3
    # at slot 12. B pictures already occupy the right slots. Leave the last
    # partial group alone: the seven pictures after the fade are all black.
    count=len(pixels)
    if count!=2752 or np.any(pixels[-7:]):
        raise ValueError("Fin de la cinématique IV41 inattendue")
    order=np.arange(count)
    groups=order[:count//15*15].reshape(-1,15)
    # Compare both known orders on small samples of the entire film. Never
    # reorder a decoder which already delivers presentation timestamps.
    green=pixels[:groups.size,32:160:8,::8,1].astype(np.int16)
    def jumps(indices):
        return int(np.abs(np.diff(green[indices],axis=1)).sum(dtype=np.int64))
    original=jumps(groups)
    groups[:,[3,6,9,12]]=groups[:,[12,3,6,9]]
    corrected=jumps(groups)
    if corrected*1.2<original:
        return order
    if original*1.2<corrected:
        return np.arange(count)
    raise ValueError("Ordre des images IV41 ambigu. Conversion interrompue.")


def compress(rgb):
    # Each block holds two colours and 16 two-bit positions between them.
    blocks=rgb.reshape(-1,48,4,64,4,3).transpose(0,1,3,2,4,5).reshape(-1,16,3).astype(np.int32)
    luma=blocks[:,:,0]*3+blocks[:,:,1]*6+blocks[:,:,2]
    rows=np.arange(len(blocks))
    lo=blocks[rows,luma.argmin(1)]
    hi=blocks[rows,luma.argmax(1)]
    delta=hi-lo
    length=np.maximum(1,(delta*delta).sum(1,dtype=np.int32))
    dots=((blocks-lo[:,None,:])*delta[:,None,:]).sum(2,dtype=np.int32)
    positions=np.clip((3*dots+(length//2)[:,None])//length[:,None],0,3).astype(np.uint32)
    def rgb555(c):
        rounded=((c*31+127)//255).astype(np.uint32)
        return 0x8000 | rounded[:,0] | (rounded[:,1]<<5) | (rounded[:,2]<<10)
    words=np.empty((len(rows),2),dtype='<u4')
    words[:,0]=rgb555(lo) | (rgb555(hi)<<16)
    words[:,1]=(positions << np.arange(0,32,2,dtype=np.uint32)).sum(1,dtype=np.uint32)
    return words.reshape(-1,6144)


def convert(cd,ffmpeg):
    with cd.open('rb') as stream:
        avi,=cd_files(stream,(b"INTRO.AVI",),folder_name=b"AVI",max_bytes=64*1024*1024)
    if avi[:4]!=b'RIFF' or avi[8:12]!=b'AVI ' or b'IV41' not in avi[:2048]:
        raise ValueError("Format de cinématique inattendu")
    frames=struct.unpack_from("<I",avi,48)[0]
    if frames!=2752: raise ValueError("Cette version du disque n'a pas été vérifiée")
    def decode(*params):
        return subprocess.run([ffmpeg,'-nostdin','-v','error','-protocol_whitelist','pipe',
            '-f','avi','-i','pipe:0',*params,'pipe:1'],input=avi,stdout=subprocess.PIPE,check=True).stdout
    audio=decode('-vn','-ac','1','-ar','15360','-f','s8')
    if abs(len(audio)-1024*frames)>3072: raise ValueError("Durée sonore incohérente")
    audio=audio[:1024*frames].ljust(1024*frames,b'\0')
    decoded=decode('-an','-vf','scale=256:192:flags=lanczos','-pix_fmt','rgb24','-f','rawvideo')
    pixels=np.frombuffer(decoded,dtype=np.uint8).reshape((frames,192,256,3))
    order=presentation_order(pixels)
    blob=bytearray(struct.pack("<4sIII",b"RVF1",frames,25600,1024).ljust(512,b'\0'))
    for i in range(0,frames,12):
        # Audio is already chronological. Reorder pictures only, before packing.
        batch=compress(pixels[order[i:i+12]])
        for j,video in enumerate(batch,i):
            blob.extend(video.tobytes())
            blob.extend(audio[j*1024:(j+1)*1024])
    if len(blob)!=512+frames*25600: raise ValueError("Conversion incomplète")
    return blob
