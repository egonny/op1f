#!/bin/zsh
# usage: render.sh name width height scale. Helium writes the png but does not exit, so stop our own instance once it is there.
cd /tmp/roads
rm -f $1.png; rm -rf /tmp/roads/prof-$1
/Applications/Helium.app/Contents/MacOS/Helium --headless=new --disable-gpu --hide-scrollbars --no-first-run --user-data-dir=/tmp/roads/prof-$1 \
  --force-device-scale-factor=$4 --window-size=$2,$3 --screenshot=/tmp/roads/$1.png file:///tmp/roads/$1.html >/dev/null 2>&1 &
P=$!
for k in {1..80}; do [[ -s $1.png ]] && break; sleep 0.25; done
sleep 0.5; kill $P 2>/dev/null; wait $P 2>/dev/null; ls -la $1.png
