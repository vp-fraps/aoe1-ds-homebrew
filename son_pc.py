"""Small nonblocking PCM output for the Libretro test player (Windows)."""
import ctypes as c
from collections import deque
import struct


class Header(c.Structure):
    _fields_ = [("data", c.c_void_p), ("length", c.c_uint32), ("recorded", c.c_uint32),
                ("user", c.c_size_t), ("flags", c.c_uint32), ("loops", c.c_uint32),
                ("next", c.c_void_p), ("reserved", c.c_size_t)]


class Output:
    def __init__(self, rate):
        self.api = c.WinDLL("winmm")
        self.handle = c.c_void_p()
        self.pending = deque()
        self.muted = False
        fmt = struct.pack("<HHIIHHH", 1, 2, rate, rate*4, 4, 16, 0)
        error = self.api.waveOutOpen(c.byref(self.handle), -1, fmt, 0, 0, 0)
        if error:
            self.handle = None

    def send(self, buffer):
        # Keep the samples alive until Windows marks the corresponding buffer done.
        if self.handle:
            while self.pending and self.pending[0][0].flags & 1:
                header, pcm = self.pending[0]
                if self.api.waveOutUnprepareHeader(self.handle, c.byref(header), c.sizeof(header)):
                    break
                self.pending.popleft()
            if buffer and not self.muted and len(self.pending)<4:
                pcm = c.create_string_buffer(buffer.tobytes())
                header = Header(c.addressof(pcm), len(buffer)*2)
                if not self.api.waveOutPrepareHeader(self.handle,c.byref(header),c.sizeof(header)):
                    if self.api.waveOutWrite(self.handle,c.byref(header),c.sizeof(header)):
                        self.api.waveOutUnprepareHeader(self.handle,c.byref(header),c.sizeof(header))
                    else:
                        self.pending.append((header,pcm))
        del buffer[:]

    def close(self):
        if self.handle:
            self.api.waveOutReset(self.handle)
            self.send([])
            self.api.waveOutClose(self.handle)
            self.handle = None
