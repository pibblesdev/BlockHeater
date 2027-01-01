# Opens Block Heater on the PS5, unless another app or game is open.
import ps5
if ps5.running(): raise SystemExit('something is open already')
ps5.send_elf('open-blockheater.elf'); print('asked the PS5 to open Block Heater')
