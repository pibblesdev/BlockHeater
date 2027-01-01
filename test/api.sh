#!/bin/bash
# The settings on the web port, against the whole app on the PC. Run: unshare -rnpf --mount-proc --kill-child bash -c 'ip link set lo up; test/api.sh'
cd "$(dirname "$(realpath "$0")")/.."; U=http://127.0.0.1:9378; bad=0
NO_DPAD=1 MONERO=1 test/preview.sh "${1:-14}" > build/api.txt 2>&1 & APP=$!
until curl -s -m 1 $U/metrics > build/api-first.txt; do kill -0 $APP 2>/dev/null || { echo "the app did not start"; tail -5 build/api.txt; exit 1; }; sleep 0.3; done
sleep 4
is() { local got; got=$(curl -s -m 5 -w '%{http_code}' "${@:3}" | tr -d '\n'); [[ "$got" == $2 ]] && echo "ok    $1" || { echo "WRONG $1: $got"; bad=1; }; }
H='X-BlockHeater: 1'
is "change two"            '{"watts": 100, "fan": 4, "monero": 1, "rat": 1, "news": 1}200' -X POST -H "$H" "$U/settings?watts=100&fan=4"
is "read them back"        '{"watts": 100, "fan": 4, "monero": 1, "rat": 1, "news": 1}200' $U/settings
is "no header"             '*error*403' -X POST "$U/settings?watts=90"
is "wrong header"          '*error*403' -X POST -H 'X-BlockHeater: 12' "$U/settings?watts=90"
is "a web page's name"     '*error*403' -X POST -H "$H" -H 'Host: 1.example.com' "$U/settings?watts=90"
is "a page asking first"   '*404' -X OPTIONS "$U/settings?watts=90"
is "changing with GET"     '*404' -H "$H" "$U/settings?watts=90"
for q in power=90 watts=49 watts=151 watts=99999999999 watts=-5 watts= watts fan=0 fan=5 rat=2 news=2 'watts=60&fna=3' 'watts=60&' 'watts=60x' 'limit=99' ''; do is "refused: '$q'" '*4??' -X POST -H "$H" "$U/settings?$q"; done
is "a very long request"   '*4??' -X POST -H "$H" "$U/settings?watts=60&$(printf 'fan=3&%.0s' {1..300})fan=3"
is "nothing of that counted" '{"watts": 100, "fan": 4, "monero": 1, "rat": 1, "news": 1}200' $U/settings
for i in $(seq 40); do curl -s -m 5 -o /dev/null -X POST -H "$H" "$U/settings?watts=$((60 + i))" & done; wait $(jobs -p | grep -v "^$APP$")
is "a price"               '{"cents": 15.0, "level": 2, "until": "Mon 7 AM"}200' -X POST -H "$H" "$U/rate?cents=15.0&level=2&until=Mon+7+AM"
is "a price without header" '*error*403' -X POST "$U/rate?cents=1&level=2&until=7+AM"
for q in 'cents=nan&level=1&until=7+AM' 'cents=inf&level=1&until=7+AM' 'cents=9&level=4&until=7+AM' 'cents=9&level=0&until=7+AM' 'cents=9&level=1&until=' 'cents=9&level=1&until=ABCDEFGHIJKLMNOPQRS' 'cents=9&level=1&until=%22' 'cents=9'; do is "refused: '$q'" '*400' -X POST -H "$H" "$U/rate?$q"; done
is "rats and Monero off"   '{"watts": 70, "fan": 2, "monero": 0, "rat": 0, "news": 0}200' -X POST -H "$H" "$U/settings?rat=0&monero=0&watts=70&fan=2&news=0"
[ "$(tr '\n' ' ' < build/data/settings.conf)" = "watts=70 fan=75 monero=0 rat=0 news=0 " ] && echo "ok    saved" || { echo "WRONG in the file: $(cat build/data/settings.conf)"; bad=1; }
sleep 2; curl -s $U/metrics > build/api-last.txt; grep -qx "blockheater_power_target_watts 70" build/api-last.txt && grep -qx "blockheater_electricity_price_cents 15" build/api-last.txt && echo "ok    numbers" || { echo "WRONG numbers"; bad=1; }
wait $APP; rc=$?; grep -E "Sanitizer|runtime error" build/api.txt | head; [ $rc = 0 ] || { echo "the app ended with $rc"; tail -5 build/api.txt; bad=1; }
[ $bad = 0 ] && echo "all right"; exit $bad
