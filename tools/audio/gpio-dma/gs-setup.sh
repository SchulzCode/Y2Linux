#!/bin/sh
# On the player: start a GPIO-DMA stream into the CS43131 and return, leaving it running.
#   aplay plays silence through the AFE at 48 kHz so the DAC stays powered (the driver powers it per PCM open);
#   tw.sh sets the DAC serial port to 48 BCLK frames, 50/50 LRCK, two 24-bit channels (FSD 0, as T6);
#   y2_gstream switches GPIO43/44/46 to GPIO mode and streams the waveform (stock bus DCM).
# env: VOL (DAC Master, default 165), N (PCM section length = frames per second), SRCLEN (source loop length,
# default N), PHASE, SECS, WCYC, RST (hard reset before re-arm, default 1), RMODE (1: 96 writes per frame, 0: exactly 44.1 kHz), DCM (TOP_DCMCTL while streaming, 7 = stock; 6 = bus DCM off: hangs the player when sustained, ask first), BUSY (1 = poll EN every 20 us instead of sleeping then spinning), GS (module debugfs name), TGEN (1 = table generator, 0 = per-bit), EXTRA (further start arguments: norefill buf_words).
TW="sh /tmp/tw.sh"
G=/sys/kernel/debug/${GS:-y2_gstream4}
[ -d $G ] || { echo "$G missing"; exit 1; }
echo "vol0=$(amixer -c Y2Audio cget numid=2 | sed -n 's/.*: values=//p') spk0=$(amixer -c Y2Audio cget numid=14 | sed -n 's/.*: values=//p')" > /tmp/gs.state
amixer -c Y2Audio cset numid=2 ${VOL:-165},${VOL:-165} >/dev/null
amixer -c Y2Audio cset numid=14 on >/dev/null
setsid sh -c 'aplay -q -D hw:Y2Audio,0 -f S16_LE -r 48000 -c 2 -t raw /dev/zero' </dev/null >/dev/null 2>&1 &
usleep 700000
$TW save
$TW asp 1 48 24 0x08 0 0x06 0 0x0e - >/dev/null
$TW st
[ -n "$TGEN" ] && echo "tgen $TGEN" > $G/cmd
echo "start ${PHASE:-0} ${SECS:-150} ${RMODE:-1} 0 ${SRCLEN:-${N:-33766}} 1 0 ${RST:-1} ${BUSY:-0} ${WCYC:-8} ${DCM:-7} ${EXTRA:-}" > $G/cmd
cat $G/out
