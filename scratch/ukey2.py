#!/usr/bin/env python3
# ukey.py — віртуальна клавіатура uinput, натискає Esc (KEY_ESC=1)
import fcntl, os, struct, time
fd = os.open("/dev/uinput", os.O_WRONLY | os.O_NONBLOCK)
fcntl.ioctl(fd, 0x40045564, 1)
for k in range(1, 120): fcntl.ioctl(fd, 0x40045565, k)
os.write(fd, struct.pack("80sHHHHi", b"ukey", 3, 1, 2, 1, 0) + b"\0" * (4 * 64 * 4))
fcntl.ioctl(fd, 0x5501); time.sleep(1.5)
ev = lambda t, c, v: os.write(fd, struct.pack("llHHi", 0, 0, t, c, v))
ev(1, 1, 1); ev(0, 0, 0); time.sleep(0.05); ev(1, 1, 0); ev(0, 0, 0); time.sleep(0.3)
fcntl.ioctl(fd, 0x5502); os.close(fd)
