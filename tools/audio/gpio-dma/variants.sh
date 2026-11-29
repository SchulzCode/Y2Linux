#!/bin/sh
S="ssh -i $HOME/.ssh/y2linux_ed25519 root@10.42.0.1"
run(){ $S 'setsid sh /tmp/rl.sh '$2' '$1' > /tmp/rl.out 2>&1 < /dev/null &'; sleep $(( $2 + 14 )); $S 'cat /tmp/rl.out' | grep -E "^(==|runs=)" | cut -c1-200; }
run base 60
$S '/etc/init.d/S90reborn stop; sleep 1'
run noreborn 60
$S 'echo 4 > /sys/class/graphics/fb0/blank; echo 4 > /sys/class/backlight/y2-backlight/bl_power'
run noreborn-blank 60
$S 'y2-radiod ctl bluetooth off; sleep 2'
run noreborn-blank-nobt 60
$S 'echo 0 > /sys/class/graphics/fb0/blank; echo 0 > /sys/class/backlight/y2-backlight/bl_power; y2-radiod ctl bluetooth on; /etc/init.d/S90reborn start'
