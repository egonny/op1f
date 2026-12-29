#!/bin/sh
# Films the page as blackout.cpp draws it, into <folder>/1.gif to 7.gif.   OPEN_FIELD=... sh test/film.sh <folder>
set -e
to=$(cd "$1" && pwd)
cd "$(dirname "$0")"
c++ -std=gnu++14 -O1 -w -DOP1F_HOST '-Dstatic_assert(...)=' -I"${OPEN_FIELD:-../../../open-field}/module" -o film film.cpp
for n in 1 2 3 4 5 6 7; do
    ./film $n | ffmpeg -loglevel error -y -f rawvideo -pix_fmt rgb24 -s 480x224 -r 30 -i - \
        -vf "scale=960:448:flags=neighbor,split[a][b];[a]palettegen=max_colors=64:stats_mode=full[p];[b][p]paletteuse=dither=none" -r 30 "$to/$n.gif"
done
