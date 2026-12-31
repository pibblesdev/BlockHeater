# A practice pool for the PC tests. Builds jobs the way Public Pool does and checks every ticket on its own, with hashlib.
# fake_pool.py <port> <good|thief|drop|junk> <seconds>
import hashlib, json, os, socket, struct, sys, threading, time
port, mode, secs = int(sys.argv[1]), sys.argv[2], float(sys.argv[3])
d = lambda b: hashlib.sha256(hashlib.sha256(b).digest()).digest()
OURS = bytes.fromhex('0014751e76e8199196d454941c45d1b3a323f1433bd6'); OTHER = bytes.fromhex('0014') + b'\x11' * 20
DIFF = 1 / 65536; BITS = 0x1f00ffff if mode == "win" else 0x1d00ffff
stats = dict(ok=0, bad=0, wins=0, conns=0, dup=0)
def coinbase(shares):
    tag = b'\x03' + (930123).to_bytes(3, 'little') + b'Public-Pool'
    head = struct.pack('<I', 2) + b'\x01' + b'\0' * 32 + b'\xff' * 4 + bytes([len(tag) + 12]) + tag
    outs = [(int(312500000 * p), s) for p, s in shares] + [(0, b'\x6a\x24\xaa\x21\xa9\xed' + b'\x22' * 32)]
    tail = b'\xff' * 4 + bytes([len(outs)]) + b''.join(struct.pack('<Q', v) + bytes([len(s)]) + s for v, s in outs) + b'\0' * 4
    return head, tail
def serve(c):
    stats['conns'] += 1; n = stats['conns']; en1 = os.urandom(4); jobs = {}; seen = set(); lock = threading.Lock(); began = time.time()
    def send(m):
        with lock: c.sendall((json.dumps(m) if n % 2 else json.dumps(m, separators=(',', ':'))).encode() + b'\n')
    def job(i):
        shares = [(1, OTHER)] if mode == 'thief' else [(.015, OTHER), (.985, OURS)] if i == 1 else [(1, OURS)]
        head, tail = coinbase(shares); prev = os.urandom(28) + b'\0' * 4; br = [os.urandom(32) for _ in range(i % 13)]; t = int(time.time())
        jobs[str(i)] = (head, tail, prev, br, t)
        send(dict(id=None, method='mining.notify', params=[str(i), b''.join(prev[k:k+4][::-1] for k in range(0, 32, 4)).hex(), head.hex(), tail.hex(), [b.hex() for b in br], '20000000', '%08x' % BITS, '%08x' % t, True]))
    def feed():
        i = 0
        try:
            while True: i += 1; job(i); time.sleep(1.5)
        except OSError: pass
    try:
        for line in c.makefile('rb'):
            m = json.loads(line); k = m['method']; p = m['params']
            if k == 'mining.subscribe': send(dict(id=m['id'], error=None, result=[[['mining.set_difficulty', 'x'], ['mining.notify', 'x']], en1.hex(), 8]))
            elif k == 'mining.suggest_difficulty': send(dict(id=None, method='mining.set_difficulty', params=[DIFF]))
            elif k == 'mining.authorize':
                send(dict(id=m['id'], error=None, result=True))
                if mode == 'junk': c.sendall(b'{"id":null,"method":"mining.notify","params":["1","zz",[[[' + b'x' * 3000 + b'\n'); continue
                threading.Thread(target=feed, daemon=True).start()
            elif k == 'mining.submit':
                _, j, en2, ntime, nonce = p; head, tail, prev, br, t = jobs[j]
                root = d(head + en1 + bytes.fromhex(en2) + tail)
                for b in br: root = d(root + b)
                h = d(struct.pack('<I', 0x20000000) + prev + root + struct.pack('<III', int(ntime, 16), BITS, int(nonce, 16)))
                v = int.from_bytes(h, 'little'); dif = 0xffff * 2 ** 208 / v; key = tuple(p[1:])
                good = dif >= DIFF * .9999 and key not in seen and int(ntime, 16) == t and len(en2) == 16
                stats['dup'] += key in seen; seen.add(key); stats['ok' if good else 'bad'] += 1
                stats['wins'] += v <= (BITS & 0xffffff) << 8 * ((BITS >> 24) - 3)
                send(dict(id=m['id'], error=None, result=True) if good else dict(id=m['id'], error=[23, 'Difficulty too low', ''], result=None))
                if mode == 'drop' and time.time() - began > 4: c.shutdown(2); return
    except (OSError, ValueError): pass
s = socket.create_server(('127.0.0.1', port)); s.settimeout(.5); end = time.time() + secs
while time.time() < end:
    try: threading.Thread(target=serve, args=(s.accept()[0],), daemon=True).start()
    except TimeoutError: pass
print('POOL', mode, stats)
