# Closes Block Heater on the PS5: waits until its GPU work has ended, then sends close-blockheater.elf. Leaves other apps alone.
import io, time, ps5
def log():
    b = io.BytesIO(); f = ps5.ftp(); f.retrbinary('RETR /data/ps5heater/heater.log', b.write); f.quit(); return b.getvalue().decode(errors='replace')
if not ps5.running(): print('app was already closed'); raise SystemExit(0)
f = ps5.ftp(); f.storbinary('STOR /data/ps5heater/stop', io.BytesIO(b'')); f.quit()
try:
    end, idle = time.time() + 40, False
    while time.time() < end and not idle: idle = 'finished, GPU idle' in log(); time.sleep(1)
    print('miner stopped, GPU idle' if idle else 'NO sign that the GPU is idle: left open', flush=True)
    if not idle: print(log()[-600:]); raise SystemExit(1)
    if ps5.running():
        ps5.send_elf('close-blockheater.elf'); end = time.time() + 20
        while ps5.running() and time.time() < end: time.sleep(1)
    print('app still open' if ps5.running() else 'app closed', flush=True)
finally:
    f = ps5.ftp(); f.delete('/data/ps5heater/stop'); f.quit()
raise SystemExit(1 if ps5.running() else 0)
