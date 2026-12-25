#!/bin/sh
# The engine on this computer and on the simulated Blackfin: the two "sound" lines must agree. Prints instructions / cycles.
#   SIM=/path/to/sim/bfin/run dev/sim.sh
cd "$(dirname "$0")" || exit 1
T=${TOOLCHAIN:-../../../../open-field/open-xy/local/toolchain/bin}
: "${SIM:?set SIM to the patched simulator (see ../README.md)}"
c++ -O2 -std=gnu++11 -o unit_host unit.cpp && ./unit_host | grep sound
"$T/bfin-elf-as" -mcpu=bf533 -o start.o start.s
for c in 0x703 0x704; do
  "$T/bfin-elf-g++" -DCOUNT=$c -mcpu=bf533 -O2 -std=gnu++11 -ffreestanding -fno-exceptions -fno-rtti -fomit-frame-pointer -nostdinc++ -S -o u.s unit.cpp &&
  "$T/bfin-elf-as" -mcpu=bf533 -o u.o u.s && "$T/bfin-elf-ld" -Ttext 0x1000 -e _start -o u$c.elf start.o u.o &&
  "$SIM" --environment virtual --model bf533 --memory-size 16m u$c.elf > c$c.txt || exit 1
done
paste c0x703.txt c0x704.txt | python3 -c "
import sys
for l in sys.stdin:
    a,b=l.split('\t'); print('  ',a if 'sound' in a else '%s %d / %d'%(a.split()[0],int(a.split()[1],16),int(b.split()[1],16)))"
