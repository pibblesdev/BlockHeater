#!/bin/bash
# The settings on the web port, against the whole app on the PC. Run: unshare -rnpf --mount-proc --kill-child bash -c 'ip link set lo up; test/api.sh'
cd "$(dirname "$(realpath "$0")")/.."; U=http://127.0.0.1:9378; bad=0
MONERO=1 test/preview.sh "${1:-14}" > build/api.txt 2>&1 & APP=$!
until curl -s -m 1 $U/metrics > build/api-first.txt; do kill -0 $APP 2>/dev/null || { echo "the app did not start"; tail -5 build/api.txt; exit 1; }; sleep 0.3; done
sleep 4
is() { local got; got=$(curl -s -m 5 -w '%{http_code}' "${@:3}" | tr -d '\n'); [[ "$got" == $2 ]] && echo "ok    $1" || { echo "WRONG $1: $got"; bad=1; }; }
H='X-BlockHeater: 1'
is "change two"            '{"power": 50, "fan": 4, "monero": 1, "rat": 1}200' -X POST -H "$H" "$U/settings?power=50&fan=4"
is "read them back"        '{"power": 50, "fan": 4, "monero": 1, "rat": 1}200' $U/settings
is "no header"             '*error*403' -X POST "$U/settings?power=90"
is "wrong header"          '*error*403' -X POST -H 'X-BlockHeater: 12' "$U/settings?power=90"
is "a web page's name"     '*error*403' -X POST -H "$H" -H 'Host: 1.example.com' "$U/settings?power=90"
is "a page asking first"   '*404' -X OPTIONS "$U/settings?power=90"
is "changing with GET"     '*404' -H "$H" "$U/settings?power=90"
for q in power=9 power=101 power=99999999999 power=-5 power= power fan=0 fan=7 rat=2 'power=60&fna=3' 'power=60&' 'power=60x' 'limit=99' ''; do is "refused: '$q'" '*4??' -X POST -H "$H" "$U/settings?$q"; done
is "a very long request"   '*4??' -X POST -H "$H" "$U/settings?power=60&$(printf 'fan=3&%.0s' {1..300})fan=3"
is "nothing of that counted" '{"power": 50, "fan": 4, "monero": 1, "rat": 1}200' $U/settings
for i in $(seq 40); do curl -s -m 5 -o /dev/null -X POST -H "$H" "$U/settings?power=$((40 + i))" & done; wait $(jobs -p | grep -v "^$APP$")
is "a price"               '{"cents": 15.0, "level": 2, "until": "Mon 7 AM"}200' -X POST -H "$H" "$U/rate?cents=15.0&level=2&until=Mon+7+AM"
is "a price without header" '*error*403' -X POST "$U/rate?cents=1&level=2&until=7+AM"
for q in 'cents=nan&level=1&until=7+AM' 'cents=inf&level=1&until=7+AM' 'cents=9&level=4&until=7+AM' 'cents=9&level=0&until=7+AM' 'cents=9&level=1&until=' 'cents=9&level=1&until=ABCDEFGHIJKLMNOPQRS' 'cents=9&level=1&until=%22' 'cents=9'; do is "refused: '$q'" '*400' -X POST -H "$H" "$U/rate?$q"; done
is "rats and Monero off"   '{"power": 65, "fan": 2, "monero": 0, "rat": 0}200' -X POST -H "$H" "$U/settings?rat=0&monero=0&power=65&fan=2"
[ "$(tr '\n' ' ' < build/data/settings.conf)" = "power=65 fan=80 monero=0 rat=0 " ] && echo "ok    saved" || { echo "WRONG in the file: $(cat build/data/settings.conf)"; bad=1; }
sleep 2; curl -s $U/metrics | grep -q "^blockheater_power_setting_ratio 0.65" && curl -s $U/metrics | grep -q "^blockheater_electricity_price_cents 15.0" && echo "ok    numbers" || { echo "WRONG numbers"; bad=1; }
wait $APP; rc=$?; grep -E "Sanitizer|runtime error" build/api.txt | head; [ $rc = 0 ] || { echo "the app ended with $rc"; tail -5 build/api.txt; bad=1; }
[ $bad = 0 ] && echo "all right"; exit $bad
