#!/bin/sh
# init of the BBTEST floppy (build.sh with BUSYBOX=<static i386 busybox>): real
# programs under a real kernel. Every line between "BBTEST start" and "BBTEST
# end" is the same on every correct x86, so two processor cores can be compared.
/bin/busybox --install -s /bin
export PATH=/bin
exec > /dev/console 2>&1
mount -t proc proc /proc
echo "BBTEST start"
t() { printf '%s ' "$1"; shift; "$@" 2>&1 | md5sum | cut -c1-32; }

# "bbquick" on the kernel command line: only the V86 and LDT tests
case "$(cat /proc/cmdline)" in *bbquick*) modetests vm86; modetests ldt16; echo "BBTEST end"; sync; poweroff -f;; esac

t seq      seq 1 30000
t awk-int  awk 'BEGIN { x = 1; for (i = 1; i <= 60000; i++) { s += i * i % 977; x = (x * 31 + i) % 1000003 } print s, x }'
t awk-fp   awk 'BEGIN { for (i = 1; i <= 20000; i++) s += sqrt(i) * sin(i) / (1 + log(i)); printf "%.9f\n", s }'
t awk-str  awk 'BEGIN { for (i = 0; i < 4000; i++) { a[i % 257] = a[i % 257] sprintf("%x", i * 2654435761 % 65536) } for (k = 0; k < 257; k++) print length(a[k]), substr(a[k], 5, 12) }'

i=0; : > /tmp/d
while [ $i -lt 1500 ]; do echo "$((i * 7919 % 1009)) line $i $((i * i % 613))" >> /tmp/d; i=$((i + 1)); done
t shell    cat /tmp/d
t sort-n   sort -n /tmp/d
t sort-k   sort -k 4,4n -k 1,1nr /tmp/d
t sed      sed -e 's/line/L/' -e '/^1[0-9] /d' -e 's/\([0-9]*\) L \([0-9]*\)/\2:\1/' /tmp/d
t grep     grep -n -E '^(2|47|9[0-9]{2}) ' /tmp/d
t tr-cut   sh -c "tr 'a-z0-9' 'A-Z1-90' < /tmp/d | cut -d' ' -f1,3 | uniq -c | tail -n 300"
t wc       wc /tmp/d

t md5      md5sum /bin/busybox
t sha1     sha1sum /bin/busybox
t sha256   sha256sum /bin/busybox
t cksum    cksum /bin/busybox
t gzip     sh -c 'gzip -9 < /bin/busybox | md5sum; gzip -1 < /bin/busybox | gunzip | md5sum'
t bzip2    sh -c 'head -c 300000 /bin/busybox | bzip2 -9 | bunzip2 | md5sum'
t dd-1     sh -c 'dd if=/bin/busybox bs=1 count=30000 2> /dev/null | od -An -tx1 | tail -n 40'
t dd-big   sh -c 'dd if=/dev/zero bs=65536 count=64 2> /dev/null | tr "\0" "q" | wc -c'
t bc       sh -c 'echo "scale=300; 4*a(1); e(1); sqrt(2)" | bc -l'
t dc       sh -c 'echo "2 2000 ^ p" | dc'
t factor   sh -c 'factor 600851475143 4294967291 1234567891011'
t expr     sh -c 'n=1; for k in 1 2 3 4 5 6 7 8 9 10 11 12; do n=$(expr $n \* $k + $k); done; echo $n'

t fork     sh -c 'for k in $(seq 1 150); do (echo $((k * k))) ; done | sort -n | tail -n 5'
t pipe     sh -c 'seq 1 4000 | while read v; do echo $((v ^ 0x55)); done | sort -u | wc -l'
t subst    sh -c 'x=; for k in $(seq 1 60); do x="$x$(echo $k | md5sum | cut -c1-2)"; done; echo $x'
t signal   sh -c 'trap "echo caught" USR1; kill -USR1 $$; echo after; (sleep 1; echo slept) & wait; echo done'
t files    sh -c 'mkdir /tmp/t; for k in $(seq 1 120); do seq $k > /tmp/t/f$k; done; cat /tmp/t/* | wc; ls /tmp/t | wc -l; rm -r /tmp/t; ls /tmp'
t diff     sh -c 'sort /tmp/d > /tmp/e; diff /tmp/d /tmp/e | wc; cmp /tmp/d /tmp/e | cut -c1-40'
t find     sh -c 'find /bin -type l | wc -l; ls -l /bin/sh | cut -c1-10'
t mem      awk 'BEGIN { for (i = 0; i < 120000; i++) m[i] = i * 3; for (i = 0; i < 120000; i += 7) s += m[i]; print s, length(m) }'

# virtual-8086 mode (not through t: the line itself is the result)
modetests vm86
# 16-bit protected-mode segments
modetests ldt16

echo "BBTEST end"
sync
poweroff -f
