# Shows what Block Heater draws on the TV right now: python3 look.py main|settings|price|credits picture.png      Needs ffmpeg.
import ftplib, io, subprocess, sys, time, ps5
page, out = sys.argv[1], sys.argv[2]
f = ps5.ftp()
try: f.delete('/data/ps5heater/look.rgba')
except ftplib.error_perm: pass
f.storbinary('STOR /data/ps5heater/look', io.BytesIO(page.encode()))
for _ in range(40):
    time.sleep(0.5); b = io.BytesIO()
    try: f.retrbinary('RETR /data/ps5heater/look.rgba', b.write, 1 << 18); break
    except ftplib.error_perm: pass
else: f.delete('/data/ps5heater/look'); sys.exit('no answer: is Block Heater open?')
f.delete('/data/ps5heater/look.rgba'); f.quit()
subprocess.run(['ffmpeg', '-v', 'error', '-y', '-f', 'rawvideo', '-pix_fmt', 'rgb0', '-s', '1920x1080', '-i', '-', '-vf', 'vflip', '-frames:v', '1', out], input=b.getvalue(), check=True)
