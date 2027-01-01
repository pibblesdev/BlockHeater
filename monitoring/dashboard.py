# Builds Block Heater's Grafana dashboard as a Kubernetes ConfigMap: python3 dashboard.py | kubectl apply -f -
# For any other Grafana: python3 dashboard.py json > dashboard.json, and import that file.
import json, sys
DS = {'type': 'prometheus', 'uid': 'prometheus'}
CENTS = 15          # a kWh, all in
panels = []
def panel(kind, title, x, y, w, h, targets, unit=None, desc=None, over=(), opts=None, **defaults):
    d = dict(defaults)
    if unit: d['unit'] = unit
    if kind == 'timeseries': d.setdefault('custom', {'lineWidth': 2, 'fillOpacity': 8, 'showPoints': 'never', 'spanNulls': 60000})
    p = dict(id=len(panels) + 1, type=kind, title=title, datasource=DS, gridPos=dict(x=x, y=y, w=w, h=h),
             fieldConfig=dict(defaults=d, overrides=[dict(matcher=dict(id='byName', options=n), properties=[dict(id=k, value=v) for k, v in ps.items()]) for n, ps in over]),
             targets=[dict(refId=chr(65 + i), datasource=DS, expr=e, legendFormat=l, **({'instant': True, 'range': False} if kind == 'stat' else {})) for i, (e, l) in enumerate(targets)])
    if desc: p['description'] = desc
    if kind == 'stat': p['options'] = dict(graphMode='none', colorMode='value', reduceOptions=dict(calcs=['lastNotNull']), **(opts or {}))
    if kind == 'timeseries': p['options'] = dict(legend=dict(displayMode='list', placement='bottom', showLegend=len(targets) > 1), tooltip=dict(mode='multi'))
    panels.append(p)
def row(title, y): panels.append(dict(id=len(panels) + 1, type='row', title=title, gridPos=dict(x=0, y=y, w=24, h=1), collapsed=False, panels=[]))
color = lambda c: {'mode': 'fixed', 'fixedColor': c}
def stat(title, x, y, w, expr, unit=None, c='text', **k): panel('stat', title, x, y, w, 4, [(expr, title)], unit, color=color(c), **k)
KWH = 'increase(blockheater_energy_joules_total[$__range]) / 3.6e6'

row('Right now', 0)
panel('stat', 'Block Heater', 0, 1, 4, 4, [('max(up{job=~".*blockheater"}) + (max(blockheater_pool_live) or vector(0))', 'state')], color={'mode': 'thresholds'}, noValue='Closed',
      thresholds=dict(mode='absolute', steps=[dict(color='text', value=None), dict(color='orange', value=1), dict(color='green', value=2)]),
      mappings=[dict(type='value', options={'0': dict(text='Closed', color='text'), '1': dict(text='Practice only', color='orange'), '2': dict(text='Mining for real', color='green')})])
panel('stat', 'Temperature now', 4, 1, 8, 4, [
      ('max(blockheater_temperature_celsius{sensor="cpu"})', 'SCE CPU'),
      ('max(blockheater_temperature_celsius{sensor="average"})', 'Average'),
      ('max(blockheater_temperature_celsius{sensor="hottest"}) * on() group_left(who) count_values("who", blockheater_hottest_sensor)', 'Hottest ({{who}})')],
      'celsius', color=color('red'), noValue='-', decimals=0, opts=dict(textMode='value_and_name', orientation='vertical'),
      desc="SCE CPU is Sony's sceKernelGetCpuTemperature. Average and Hottest are about the 16 numbered chip sensors; the number in brackets is the hottest one's.")
stat('Heat', 12, 1, 3, 'blockheater_power_watts', 'watt', 'orange', noValue='-', desc="The main chip's two supplies. The whole PS5 uses more.")
stat('Fan', 15, 1, 3, 'blockheater_fan_duty_ratio', 'percentunit', 'blue', noValue='-')
stat('Guesses per second', 18, 1, 3, 'blockheater_hashes_per_second', 'short', 'green', decimals=2, noValue='-')
stat('Heat setting', 21, 1, 3, 'blockheater_power_target_watts', 'watt', noValue='-', desc='Chosen with the d-pad, for the main chip. From version 2.1 on.')

row('In the time shown', 5)
stat('Best ticket', 0, 6, 4, 'max(max_over_time(blockheater_best_ticket_difficulty[$__range]))', 'short', 'yellow', noValue='-', desc='Practice runs count here too.')
stat('A win needs', 4, 6, 4, 'max(max_over_time(blockheater_network_difficulty[$__range]) > 0)', 'short', noValue='-')
stat('Tickets the pool accepted', 8, 6, 4, 'sum(increase(blockheater_pool_accepted_total[$__range]))', 'short', 'green', decimals=0, noValue='0')
stat('Peak temperature', 12, 6, 3, 'max(max_over_time(blockheater_temperature_celsius[$__range]))', 'celsius', 'red', noValue='-', desc='The highest reading in the time shown, SCE CPU or any chip sensor.')
stat('Blocks won', 15, 6, 3, 'sum(max_over_time(blockheater_blocks_won_total[$__range]))', 'short', 'yellow', decimals=0, noValue='0')
stat('Heat made', 18, 6, 3, f'sum({KWH})', 'kwatth', 'orange', decimals=2, noValue='0', desc='Energy used by the main chip while the app was open.')
stat('Cost of that', 21, 6, 3, f'sum({KWH}) * {CENTS / 100}', 'currencyUSD', decimals=2, noValue='0', desc=f'At {CENTS} cents a kWh, for the main chip only.')

row('Over time', 10)
panel('timeseries', 'Temperature', 0, 11, 12, 8, [(f'blockheater_temperature_celsius{{sensor="{s}"}}', n) for s, n in (('cpu', 'SCE CPU'), ('average', 'Average'), ('hottest', 'Hottest'))], 'celsius',
      over=[('SCE CPU', {'color': color('orange')}), ('Average', {'color': color('blue')}), ('Hottest', {'color': color('#f078b4')})])
panel('timeseries', 'Heat', 12, 11, 12, 8, [('blockheater_power_watts', 'Heat')], 'watt', color=color('orange'), min=0)
panel('timeseries', 'Guesses per second', 0, 19, 12, 8, [('blockheater_hashes_per_second', 'Guesses per second')], 'short', color=color('green'), min=0)
panel('timeseries', 'Fan', 12, 19, 12, 8, [('blockheater_fan_duty_ratio', 'Fan')], 'percentunit', color=color('blue'), min=0)

row('The whole PS5, games too (ps5-exporter)', 27)
panel('timeseries', 'SCE CPU temperature', 0, 28, 12, 8, [('ps5_temperature_celsius{sensor="cpu"}', 'CPU')], 'celsius', color=color('orange'))
panel('timeseries', 'Fan', 12, 28, 12, 8, [('ps5_fan_duty_ratio', 'Fan')], 'percentunit', color=color('blue'), min=0)
IDLE, CPU = 'name=~"idle|SceIdleCpuRv"', 'rate(ps5_process_cpu_seconds_total%s[2m])'
ALL = 'scalar(sum(' + CPU % '' + '))'       # about 16: one per processor thread
panel('timeseries', 'CPU usage', 0, 36, 12, 8, [('1 - sum(' + CPU % ('{' + IDLE + '}') + ') / ' + ALL, 'CPU usage')], 'percentunit', color=color('green'), min=0,
      desc='Of all 16 processor threads together.')
panel('timeseries', 'CPU usage by program', 12, 36, 12, 8, [('topk(8, sum by (name) (' + CPU % ('{' + IDLE.replace('=~', '!~') + '}') + ') / ' + ALL + ')', '{{name}}')], 'percentunit', min=0,
      desc="The 8 busiest at each moment, as a share of the whole processor. Block Heater and games are called eboot.bin.", custom={'lineWidth': 2, 'fillOpacity': 0, 'showPoints': 'never', 'spanNulls': 60000})
panels[-1]['options']['legend'].update(displayMode='table', placement='right', showLegend=True, calcs=['lastNotNull'])
panels[-1]['options']['tooltip']['sort'] = 'desc'
panel('timeseries', 'All 16 chip sensors', 0, 44, 24, 10, [('sort_desc(label_replace(ps5_temperature_celsius{sensor=~"soc.*"}, "n", "$1", "sensor", "soc(.*)"))', '{{n}}')], 'celsius',
      desc="Sony doesn't say where on the chip each one is.", custom={'lineWidth': 2, 'fillOpacity': 0, 'showPoints': 'never', 'spanNulls': 60000})
panels[-1]['options'] = dict(legend=dict(displayMode='table', placement='right', showLegend=True, calcs=['lastNotNull', 'max']), tooltip=dict(mode='multi', sort='desc'))

# Both miners side by side, just below "Right now".
for p in panels: p['gridPos']['y'] += 9 if p['gridPos']['y'] >= 5 else 0
row('Bitcoin and Monero', 5)
STEPS = {'lineWidth': 2, 'fillOpacity': 0, 'showPoints': 'never', 'spanNulls': 60000, 'lineInterpolation': 'stepAfter'}
panel('timeseries', 'Bitcoin guesses per second (GPU)', 0, 6, 8, 8, [('blockheater_hashes_per_second', 'Bitcoin')], 'short', color=color('green'), min=0)
panel('timeseries', 'Monero guesses per second (CPU)', 8, 6, 8, 8, [('blockheater_monero_hashes_per_second', 'Monero')], 'short', color=color('orange'), min=0)
panel('timeseries', 'Monero tickets accepted', 16, 6, 8, 8, [('blockheater_monero_accepted_total', 'Accepted'), ('blockheater_monero_rejected_total', 'Turned down')], 'short', min=0, decimals=0, custom=STEPS,
      desc="Since the app started. HashVault shares every block it finds by these. Turned down should stay near 0.")

board = dict(uid='blockheater', title='Block Heater', tags=['ps5'], schemaVersion=39, version=1, refresh='10s', time={'from': 'now-3h', 'to': 'now'}, panels=panels)
if 'json' in sys.argv:      # Grafana asks for the data source when it imports this
    board = json.loads(json.dumps(board).replace(json.dumps(DS), json.dumps(DS | {'uid': '${DS_PROMETHEUS}'})))
    print(json.dumps({'__inputs': [dict(name='DS_PROMETHEUS', label='Prometheus', type='datasource', pluginId='prometheus', pluginName='Prometheus')], **board}, indent=1))
else: print(json.dumps(dict(apiVersion='v1', kind='ConfigMap', metadata=dict(name='blockheater-dashboard', namespace='observability', labels=dict(grafana_dashboard='1')), data={'blockheater.json': json.dumps(board)}), indent=1))
