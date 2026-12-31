# Makes src/tip.inc, the address and QR code on the Credits page: python3 tip.py bc1...      Needs segno (pip install segno).
import sys, segno
a = sys.argv[1]; assert a.startswith('bc1') and a.islower()
q = segno.make('BITCOIN:' + a.upper(), error='m', micro=False, boost_error=False)       # capitals make a smaller code; wallets read both
rows = [''.join('#' if m else ' ' for m in r) for r in q.matrix]
with open('src/tip.inc', 'w') as f:
    f.write(f'// Made by tip.py.\n#define TIP_ADDRESS "{a}"\n#define TIP_SIZE {len(rows)}\nstatic const char *const tip_code[TIP_SIZE] = {{\n' + ''.join(f'    "{r}",\n' for r in rows) + '};\n')
