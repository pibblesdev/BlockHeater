# The PS5 as the scripts see it. Its address comes from the PS5 variable, or from a file ps5.txt in this folder.
import ftplib, os, socket, urllib.request
HERE = os.path.dirname(os.path.abspath(__file__))
def _address():
    if os.environ.get('PS5'): return os.environ['PS5']
    try: return open(HERE + '/ps5.txt').read().strip()
    except OSError: raise SystemExit("Write your PS5's address, like 192.168.1.30, into ps5.txt")
IP = _address()
def ftp():
    f = ftplib.FTP(); f.connect(IP, 2121, 20); f.login(); f.voidcmd('TYPE I'); return f
def running():          # is an app or game open? pldmgr knows
    d = urllib.request.urlopen(f'http://{IP}:8084/processes_list', timeout=10).read().decode()
    if 'pldmgr.elf' not in d: raise SystemExit('unexpected process list')
    return '"eboot.bin"' in d
def send_elf(name):     # to the ELF loader, once: never repeat one that seems to have failed without a look at the log
    s = socket.create_connection((IP, 9021), 10); s.sendall(open(f'{HERE}/build/{name}', 'rb').read()); s.shutdown(socket.SHUT_WR); s.settimeout(8)
    try:
        while s.recv(4096): pass
    except OSError: pass
    s.close()
