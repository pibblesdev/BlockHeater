# Updates the installed app once it is closed: uploads the new eboot.bin beside it and checks it, then copies the other
# files into the app's folder and swaps eboot.bin in last.
import time as clock; began = clock.time()
import ftplib, io, os, sys, time
from ps5 import ftp, running
here = os.path.dirname(os.path.abspath(__file__)); new, app = '/data/ps5heater/eboot.new', '/data/homebrew/PPSA99580/eboot.bin'
def raw():          # signed files as they are; the command switches back and forth
    f = ftp()
    if 'disabled' not in f.sendcmd('SELF') and 'disabled' not in f.sendcmd('SELF'): sys.exit('no raw mode')
    return f
mine = open(here + '/build/PPSA99580/eboot.bin', 'rb').read()
for go in range(8):         # the PS5's FTP server drops a connection now and then: go on where it stopped
    try:
        f = raw(); at = (f.size(new) or 0) if go else 0
        if at > len(mine): at = 0
        if at < len(mine) or not go: f.storbinary('STOR ' + new, io.BytesIO(mine[at:]), 1 << 18, rest=at or None)
        f.voidcmd('SITE CHMOD 755 ' + new); f.voidcmd('TYPE I'); f.quit()
        break
    except (OSError, EOFError, ftplib.error_temp) as e: print('again:', e, flush=True); time.sleep(1)
else: sys.exit('the upload does not get through')
for _ in range(4):
    try: f = raw(); back = io.BytesIO(); f.retrbinary('RETR ' + new, back.write, 1 << 18); f.quit(); break
    except (OSError, EOFError, ftplib.error_temp) as e: print('again:', e, flush=True); time.sleep(1)
if back.getvalue() != mine: sys.exit('upload differs from the build')
print('uploaded and checked after %.0f s' % (clock.time() - began), flush=True)
end = time.time() + 900
while running():
    if time.time() > end: sys.exit('the app was not closed in time; nothing swapped')
    time.sleep(2)
f = ftp(); src = here + '/build/PPSA99580'; dst = os.path.dirname(app)
for root, dirs, files in os.walk(src):
    for d in dirs:
        try: f.mkd(dst + os.path.join(root, d)[len(src):])
        except ftplib.error_perm: pass          # it is there
    for n in files:
        p = os.path.join(root, n); r = dst + p[len(src):]
        if n == 'eboot.bin' or n == 'libc.prx': continue     # libc.prx never changes
        with open(p, 'rb') as h: f.storbinary('STOR ' + r, h, 1 << 18)
        if n.endswith('.elf'): f.voidcmd('SITE CHMOD 755 ' + r); f.voidcmd('TYPE I')
        back = io.BytesIO(); f.retrbinary('RETR ' + r, back.write)
        if back.getvalue() != open(p, 'rb').read(): sys.exit('not copied right: ' + r)
        print('copied', r[len(dst):], flush=True)
f.rename(app, app + '.old'); f.rename(new, app); f.delete(app + '.old'); f.quit()
print('swapped in after %.0f s' % (clock.time() - began), flush=True)
