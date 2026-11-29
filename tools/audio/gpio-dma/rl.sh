#!/bin/sh
# usage: rl.sh <seconds> <label>   one 24-bit stream with Wi-Fi off; prints the run log; leaves Wi-Fi on afterwards
D=${1:-30}; L=${2:-run}
S=$(ls -d /sys/devices/platform/*audio-hires)
f(){ sed -n 's/.*functions=\(0x[0-9a-f]*\).*/\1/p' /sys/devices/platform/18070000.connectivity/status; }
y2-radiod ctl wifi off-runtime; while [ "$(f)" != "0x1" ]; do usleep 20000; done; sleep 1
v0=$(amixer -c Y2Audio cget numid=2 | sed -n 's/.*: values=//p'); amixer -c Y2Audio cset numid=2 60,60 >/dev/null
echo "== $L $D s start $(cut -d' ' -f1 /proc/uptime)"
(for i in $(seq $((D/10))); do cat /tmp/tone24-48000.s24le; done) | aplay -q -D hw:Y2Audio,3 -f S24_LE -r 48000 -c 2 -t raw --period-size=1024 --buffer-size=4096 &
P=$!
sleep $((D-1)); cat $S/runlog | head -40
wait $P
cat $S/state | cut -c1-110
amixer -c Y2Audio cset numid=2 $v0 >/dev/null
y2-radiod ctl wifi on-runtime
