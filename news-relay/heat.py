#!/usr/bin/python3
"""Tells Block Heater the electricity price every minute, and sets its heat when the price changes: more while it is cheap.
A change made by hand stays until the next price. While the app is closed nothing happens; when it opens, it gets the heat of that moment."""
import datetime, json, os, sys, time, urllib.parse, urllib.request
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import rates
HEAT = {rates.OFF: 140, rates.MID: 100, rates.ON: 80}      # watts for the main chip, 50 to 150
APP, STATE = os.environ['APP'], sys.argv[1]

def post(path, **values):
    r = urllib.request.Request(APP + path + '?' + urllib.parse.urlencode(values), method='POST', headers={'X-BlockHeater': '1'})
    with urllib.request.urlopen(r, timeout=5) as a: return a.read(500).decode()
def period(t): return f'{rates.next_change(t):%Y-%m-%d %H}'     # when this price ends is its name
def once(t, done):
    """Returns the period whose heat has been set."""
    now = rates.level(t)
    post('/rate', cents=rates.CENTS[now], level=now, until=rates.until(t))
    if period(t) == done: return done
    print(f'{rates.NAMES[now]} until {rates.until(t)}: heat {HEAT[now]} W:', post('/settings', watts=HEAT[now]).strip(), flush=True)
    return period(t)

if __name__ == '__main__':
    try: done = open(STATE).read().strip()
    except OSError: done = ''
    if datetime.date.today() >= rates.VALID_UNTIL: print('the prices in rates.py are out of date', flush=True)
    while True:
        try: new = once(datetime.datetime.now(), done)
        except (OSError, ValueError): new = done            # closed, asleep or another version
        if new != done:
            done = new
            with open(STATE + '.new', 'w') as f: f.write(done)
            os.replace(STATE + '.new', STATE)
        time.sleep(60 - time.time() % 60 + 1)
