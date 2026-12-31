# A practice Monero pool for the PC tests: fake_monero.py <port> <good|deny> <seconds>. The key changes when the file named by $NEWKEY appears.
# It checks everything but the hash itself; the real pool does that (test/monero.sh real).
import json, os, socket, sys, threading, time
port, mode, secs = int(sys.argv[1]), sys.argv[2], float(sys.argv[3])
TARGET = 0xffffffff // 300; stats = dict(ok=0, bad=0, logins=0, alive=0, jobs=0)
def serve(c):
    jobs = {}; seen = set(); lock = threading.Lock(); sid = os.urandom(8).hex()
    def send(m):
        with lock: c.sendall(json.dumps(m, separators=(',', ':')).encode() + b'\n')
    def job():
        n = str(len(jobs) + 1); new = os.path.exists(os.environ.get('NEWKEY', '/none')); stats['jobs'] += 1
        jobs[n] = os.urandom(39) + bytes(4) + os.urandom(33)
        return dict(blob=jobs[n].hex(), job_id=n, target=TARGET.to_bytes(4, 'little').hex(), id=sid, height=100 + new, algo='rx/0', seed_hash=('22' if new else '11') * 32)
    def feed():
        try:
            while True: time.sleep(2); send(dict(jsonrpc='2.0', method='job', params=job()))
        except OSError: pass
    try:
        for line in c.makefile('rb'):
            m = json.loads(line); p = m['params']
            if m['method'] == 'login':
                stats['logins'] += 1
                if mode == 'deny': send(dict(id=1, jsonrpc='2.0', error=dict(code=-1, message='Invalid address'), result=None)); continue
                assert len(p['login']) == 95 and p['algo'] == ['rx/0']
                send(dict(id=1, jsonrpc='2.0', error=None, result=dict(id=sid, job=job(), status='OK'))); threading.Thread(target=feed, daemon=True).start()
            elif m['method'] == 'keepalived': stats['alive'] += 1; send(dict(id=m['id'], jsonrpc='2.0', error=None, result=dict(status='KEEPALIVED')))
            elif m['method'] == 'submit':
                h = bytes.fromhex(p['result']); key = (p['job_id'], p['nonce'])
                good = p['id'] == sid and p['job_id'] in jobs and key not in seen and len(p['nonce']) == 8 and len(h) == 32 and int.from_bytes(h[24:], 'little') < (TARGET + 1) << 32
                seen.add(key); stats['ok' if good else 'bad'] += 1
                send(dict(id=m['id'], jsonrpc='2.0', error=None, result=dict(status='OK')) if good else dict(id=m['id'], jsonrpc='2.0', error=dict(code=-1, message='Bad ticket'), result=None))
    except (OSError, ValueError): pass
s = socket.create_server(('127.0.0.1', port)); s.settimeout(.5); end = time.time() + secs
while time.time() < end:
    try: threading.Thread(target=serve, args=(s.accept()[0],), daemon=True).start()
    except TimeoutError: pass
    print('MONERO POOL', stats, flush=True)
