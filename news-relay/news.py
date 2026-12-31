#!/usr/bin/python3
"""Writes the latest headlines to a text file for BlockHeater's news ticker: one per line, source and headline with a tab between.
Every run picks other ones: what was sent before only comes back when there is nothing new. The app reads the file every 10 minutes."""
import concurrent.futures, datetime, json, os, random, re, sys, time, unicodedata, urllib.request
import xml.etree.ElementTree as ET
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import rates
MOST = 32       # what the app takes
# Name on the TV and feed; any RSS feed works. The first ones of a feed are the most important, so only those count.
FRESH = 25
FEEDS = [('BBC', 'https://feeds.bbci.co.uk/news/world/rss.xml'), ('The Guardian', 'https://www.theguardian.com/world/rss'), ('DW', 'https://rss.dw.com/rdf/rss-en-top'),
         ('France 24', 'https://www.france24.com/en/rss'), ('Al Jazeera', 'https://www.aljazeera.com/xml/rss/all.xml'), ('NPR', 'https://feeds.npr.org/1001/rss.xml'),
         ('Ars Technica', 'https://feeds.arstechnica.com/arstechnica/index'), ('Quanta', 'https://www.quantamagazine.org/feed/'), ('NASA', 'https://www.nasa.gov/feed/')]
HERE = os.path.dirname(os.path.abspath(__file__))
if os.path.exists(HERE + '/feeds.txt'):         # your own: a line each, the name, a tab and the address
    with open(HERE + '/feeds.txt', encoding='utf-8') as f: FEEDS = [tuple(l.rstrip('\n').split('\t')) for l in f if '\t' in l]
JUNK = re.compile(r'\b(best .*\b20\d\d|deals?|coupons?|promo codes?|discounts?|% off|gift guide|help us reach|donate (now|today)|last (day|chance) to)\b', re.I)
OUT = sys.argv[1]; SENT = OUT + '.sent'

def clean(text):        # only what the app's font has; no control characters
    text = re.sub(r'\s+', ' ', unicodedata.normalize('NFC', text or '')).strip()
    text = ''.join(c for c in text if ' ' <= c <= '~' or '\u00a1' <= c <= '\u017f' or c in '\u2013\u2014\u2018\u2019\u201c\u201d\u2026')
    return text if len(text) <= 160 else text[:157].rsplit(' ', 1)[0] + '...'

def fetch(feed):
    name, url = feed
    try:
        with urllib.request.urlopen(urllib.request.Request(url, headers={'User-Agent': 'rss-reader'}), timeout=15) as r: data = r.read(3 << 20)
        if b'<!DOCTYPE' in data[:2000] or b'<!ENTITY' in data: raise ValueError('not a plain feed')
        titles, reader = [], ET.XMLPullParser(['end'])        # piece by piece: a cut-off or broken end does no harm
        reader.feed(data.lstrip())
        try:
            for _, i in reader.read_events():
                if i.tag.split('}')[-1] in ('item', 'entry'): titles.append(clean(i.findtext('{*}title'))); i.clear()
        except ET.ParseError:
            if not titles: raise
        return [(name, t) for t in titles if len(t) > 10 and not JUNK.search(t)][:FRESH]
    except Exception as e: print(f'{name}: {e}', file=sys.stderr); return []

# Two prices for the app's estimates, in a line that older versions skip: dollars for a billion Monero guesses, and for a kWh right now.
def ask(url):
    with urllib.request.urlopen(urllib.request.Request(url, headers={'User-Agent': 'curl/8'}), timeout=15) as r: return json.loads(r.read(1 << 20))
def monero():
    try:
        net = ask('https://api.hashvault.pro/v3/monero/stats')['network_statistics']
        price = ask('https://api.coingecko.com/api/v3/simple/price?ids=monero&vs_currencies=' + rates.CURRENCY)['monero'][rates.CURRENCY]
        return net['value'] / 1e12 * price / net['difficulty'] * 1e9 * (1 - 0.009)       # the pool keeps 0.9%
    except Exception as e: print(f'prices: {e}', file=sys.stderr); return 0
with concurrent.futures.ThreadPoolExecutor(4) as pool: lists = [l for l in pool.map(fetch, FEEDS) if l]
try: sent = json.load(open(SENT))           # headline: when it was last sent
except (OSError, ValueError): sent = {}
now, seen, lines = time.time(), set(), []
def take(waiting):      # one of each in turn, the papers in another order every time
    while waiting and len(lines) < MOST:
        random.shuffle(waiting)
        for l in waiting:
            name, t = l.pop(0)
            if t not in seen and len(lines) < MOST: seen.add(t); lines.append(name + '\t' + t)
        waiting = [l for l in waiting if l]
take([n for n in ([h for h in l if h[1] not in sent] for l in lists) if n])
take([[h] for h in sorted((h for l in lists for h in l if h[1] in sent), key=lambda h: sent[h[1]])[:MOST]])     # nothing new left: the longest ago first
if lines:
    sent = {t: at for t, at in sent.items() if now - at < 3 * 86400} | {l.split('\t')[1]: now for l in lines}
    for path, text in (OUT, '\n'.join([f'#money {monero():.6f} {rates.with_everything(datetime.datetime.now()):.4f}'] + lines) + '\n'), (SENT, json.dumps(sent)):
        with open(path + '.new', 'w', encoding='utf-8') as f: f.write(text)
        os.replace(path + '.new', path)
elif os.path.exists(OUT) and now - os.path.getmtime(OUT) > 12 * 3600: os.truncate(OUT, 0)    # old news is no news
print(len(lines), 'headlines from', len(lists), 'papers')
sys.exit(not lines)
