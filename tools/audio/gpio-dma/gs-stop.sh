#!/bin/sh
# On the player: end the GPIO-DMA stream (pads back to the AFE first, inside the module), then the DAC registers back
# while aplay still keeps the DAC powered, then stop aplay and put volume and speaker switch back.
TW="sh /tmp/tw.sh"
G=/sys/kernel/debug/${GS:-y2_gstream4}
$TW st
echo stop > $G/cmd
grep -E "^(state|end|AP_DMA)" $G/out
$TW restore >/dev/null
kill $(pidof aplay) 2>/dev/null
usleep 300000
. /tmp/gs.state
amixer -c Y2Audio cset numid=2 $vol0 >/dev/null
amixer -c Y2Audio cset numid=14 $spk0 >/dev/null
pidof aplay || echo "aplay ended"
echo "show" > $G/cmd; cat $G/out | tail -2
