"""What electricity costs, for news.py (the cost estimate) and heat.py (the schedule). This is a made-up example: put in your own prices and hours."""
import datetime
OFF, MID, ON = 1, 2, 3          # cheap, in between, dear
CURRENCY = 'usd'                # what CENTS are in; Monero's price is asked for in the same
NAMES = {OFF: 'Off-peak', MID: 'Mid-peak', ON: 'On-peak'}
CENTS = {OFF: 10.0, MID: 15.0, ON: 20.0}        # a kWh. One price all day? Return OFF in level() and set only that one
VALID_UNTIL = datetime.date(2100, 1, 1)         # after this day heat.py says in its log that the prices are old
HOLIDAYS = set()                # days that are cheap all day, like '2027-01-01'

def level(t):
    if t.weekday() > 4 or t.strftime('%Y-%m-%d') in HOLIDAYS or not 7 <= t.hour < 19: return OFF
    return MID if 11 <= t.hour < 17 else ON
def next_change(t):         # the hour at which another price begins, at most a week away
    now, t = level(t), t.replace(minute=0, second=0, microsecond=0)
    for _ in range(7 * 24):
        t += datetime.timedelta(hours=1)
        if level(t) != now: break
    return t
def until(t):               # "7 PM", or "Mon 7 AM" when that is not within a day
    n = next_change(t)
    return (f'{n:%a} ' if n - t > datetime.timedelta(hours=24) else '') + f'{n.hour % 12 or 12} {"AM" if n.hour < 12 else "PM"}'
def with_everything(t):     # dollars a kWh, with everything that comes on top: delivery, taxes, rebates
    return CENTS[level(t)] / 100
