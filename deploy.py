# Copies build/PPSA99580 to the PS5 over FTP: temporary folder, size check, then one rename into /data/homebrew.
import ftplib, os, sys
from ps5 import ftp
here = os.path.dirname(os.path.abspath(__file__)); src = here + '/build/PPSA99580'
tmp, dst = '/data/ps5heater/upload', '/data/homebrew/PPSA99580'
f = ftp()
def names(d):
    out = []; f.retrlines('LIST ' + d, out.append); return [l.split(None, 8)[-1] for l in out]
if 'PPSA99580' in names('/data/homebrew'): sys.exit('already installed: remove or update it by hand')
def mkd(d):
    try: f.mkd(d)
    except ftplib.error_perm as e: print('mkdir', d, e)
for d in ('/data/ps5heater', tmp, tmp + '/sce_sys', tmp + '/sce_module', tmp + '/fonts', tmp + '/payloads'): mkd(d)
f.voidcmd('SITE CHMOD 777 /data/ps5heater')
for root, _, files in os.walk(src):
    for n in files:
        p = os.path.join(root, n); r = tmp + p[len(src):]
        with open(p, 'rb') as h: f.storbinary('STOR ' + r, h, 1 << 18)
        f.voidcmd('SITE CHMOD 755 ' + r); f.voidcmd('TYPE I')
        size = f.size(r); print(r, size, 'OK' if size == os.path.getsize(p) else 'SIZE DIFFERS (local %d)' % os.path.getsize(p))
if '--no-move' not in sys.argv: f.rename(tmp, dst); print('installed', dst)
f.quit()
