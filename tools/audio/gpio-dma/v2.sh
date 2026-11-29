#!/bin/sh
S="ssh -i $HOME/.ssh/y2linux_ed25519 root@10.42.0.1"
P=/sys/module/y2_hires/parameters/refill_gap_us
run(){ $S "echo $3 > $P; setsid sh /tmp/rl.sh $2 $1 > /tmp/rl.out 2>&1 < /dev/null &"; sleep $(( $2 + 14 )); $S 'cat /tmp/rl.out' | grep -E "^(==|runs=|[0-9]+ -?[0-9]+ )" | cut -c1-220; }
run gap0 60 0
run gap300 60 300
run gap0b 60 0
run gap300b 60 300
$S "echo 0 > $P"
