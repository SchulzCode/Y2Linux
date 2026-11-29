#!/bin/sh
# On the player: extra supply current of the GPIO-DMA stream, from the battery voltage with charging inhibited (no meter).
# The AFE plays zeros the whole time (DAC on); the stream is switched on and off T seconds at a time, Z S Z S ... Z.
# /tmp/pw.log: "state t_ms uV idle_jiffies". Voltage steps at the switch instants = current step x battery resistance;
# the end of the run toggles charging (about 450 mA) to calibrate that resistance. env: GS, T (20), VOL (120), CYC (6), TGEN (1 = table generator).
B=/sys/class/power_supply/BAT0
T=${T:-20}; VOL=${VOL:-120}; GS=${GS:-y2_gstream20}; CYC=${CYC:-6}
G=/sys/kernel/debug/$GS
START=${START:-"start 0 100 1 0 48000 1 0 1 0 5 6 0 131072 0 12 0 0 0 0 350 10 4"}
PCMF=${PCMF:-/tmp/gsN48000.raw}
MODE=${MODE:-stream}	# stream: S = GPIO-DMA stream on top of AFE zeros; aplay: S = AFE zeros on, Z = no audio at all
LOG=/tmp/pw.log; : > $LOG; echo none > /tmp/pw.state
cleanup(){ echo auto > $B/charge_behaviour; echo stop > $G/cmd 2>/dev/null; kill $LP 2>/dev/null; sh /tmp/gs-stop.sh >/dev/null 2>&1; pkill aplay; }
trap cleanup EXIT
echo pcmclear > $G/cmd; cat ${PCMF:-/tmp/gsN48000.raw} > $G/pcm
echo "tgen ${TGEN:-0}" > $G/cmd
echo inhibit-charge > $B/charge_behaviour
# set up the DAC (24-bit frames) and the AFE zeros, then stop the stream; keep the AFE running
DCM=6 WCYC=5 GS=$GS SRCLEN=48000 EXTRA="0 131072 0 12 0 0 0 0 350 10 4" VOL=$VOL N=48000 PHASE=0 SECS=100 sh /tmp/gs-setup.sh >/dev/null
echo stop > $G/cmd; sleep 2
[ "$MODE" = aplay ] && { sh /tmp/gs-stop.sh >/dev/null 2>&1; pkill aplay; sleep 2; }
(
	while :; do
		read cpu u n1 s id rest < /proc/stat
		read st < /tmp/pw.state
		echo "$st $(date +%s%N | cut -c1-13) $(cat $B/voltage_now) $id" >> $LOG
		usleep 450000
	done
) &
LP=$!
sleep 25
n=0
while [ $n -lt $CYC ]; do
	echo Z > /tmp/pw.state; sleep $T
	echo S > /tmp/pw.state
	if [ "$MODE" = aplay ]; then setsid sh -c 'aplay -q -D hw:Y2Audio,0 -f S16_LE -r 48000 -c 2 -t raw /dev/zero' </dev/null >/dev/null 2>&1 & else echo "$START" > $G/cmd; fi
	sleep $T
	if [ "$MODE" = aplay ]; then pkill aplay; else echo stop > $G/cmd; fi; n=$((n+1))
done
echo Z > /tmp/pw.state; sleep $T
n=0
while [ $n -lt 3 ]; do
	echo auto > $B/charge_behaviour; echo C > /tmp/pw.state; sleep 12
	echo inhibit-charge > $B/charge_behaviour; echo Z > /tmp/pw.state; sleep 12; n=$((n+1))
done
echo done > /tmp/pw.state; sleep 1
echo done >> $LOG
