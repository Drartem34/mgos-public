#!/usr/bin/env python3
# uclick.py BTN [hold_s] — віртуальна миша через /dev/uinput, клік кнопкою (left|right) у поточній позиції курсора
import fcntl, os, struct, sys, time
UI_SET_EVBIT=0x40045564; UI_SET_KEYBIT=0x40045565; UI_SET_RELBIT=0x40045566
UI_DEV_CREATE=0x5501; UI_DEV_DESTROY=0x5502
EV_SYN,EV_KEY,EV_REL=0,1,2; REL_X,REL_Y=0,1
BTN={"left":0x110,"right":0x111,"esc":1}
btn=BTN[sys.argv[1]]; hold=float(sys.argv[2]) if len(sys.argv)>2 else 0.05
fd=os.open('/dev/uinput',os.O_WRONLY|os.O_NONBLOCK)
fcntl.ioctl(fd,UI_SET_EVBIT,EV_KEY); fcntl.ioctl(fd,UI_SET_EVBIT,EV_REL)
for b in BTN.values(): fcntl.ioctl(fd,UI_SET_KEYBIT,b)
fcntl.ioctl(fd,UI_SET_RELBIT,REL_X); fcntl.ioctl(fd,UI_SET_RELBIT,REL_Y)
dev=struct.pack('80sHHHHi',b'uclick',3,1,1,1,0)+b'\0'*(4*64*4)
os.write(fd,dev); fcntl.ioctl(fd,UI_DEV_CREATE); time.sleep(1.5)
def ev(t,c,v): os.write(fd,struct.pack('llHHi',0,0,t,c,v))
ev(EV_REL,REL_X,3); ev(EV_SYN,0,0); time.sleep(0.1); ev(EV_REL,REL_X,-3); ev(EV_SYN,0,0); time.sleep(0.1)
for _ in range(2):
  ev(EV_KEY,btn,1); ev(EV_SYN,0,0); time.sleep(hold); ev(EV_KEY,btn,0); ev(EV_SYN,0,0); time.sleep(0.08)
ev(EV_KEY,btn,0); ev(EV_SYN,0,0); time.sleep(0.2)
fcntl.ioctl(fd,UI_DEV_DESTROY); os.close(fd)
