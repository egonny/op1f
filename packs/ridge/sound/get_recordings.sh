#!/bin/sh
# The recordings everything is measured against: jRhodes3d by Jeff Learman. Needs git and ffmpeg.
cd "$(dirname "$0")" || exit 1
[ -d jr ] || { git clone https://github.com/sfzinstruments/jlearman.jRhodes3d jr && git -C jr checkout -q 4508215a0ec6613a2af19d6f4dc7b329e0e7bba0; } || exit 1
mkdir -p w
for f in jr/jRhodes3d-mono/*.flac; do ffmpeg -loglevel error -y -i "$f" -ac 1 -ar 44100 -c:a pcm_f32le "w/$(basename "$f" .flac).wav"; done
