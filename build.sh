#!/bin/sh
# Build Mini Map Quest: The Isle Edition on Linux with mingw-w64.
#   sudo apt install g++-mingw-w64-x86-64
set -e
cd "$(dirname "$0")"
mkdir -p dist_release third_party/obj
# 1) libwebp decoder (static)
if [ ! -f third_party/libwebpdecode.a ]; then
  cd third_party/libwebp-1.5.0
  for f in src/dec/*.c src/dsp/*.c src/utils/*.c; do
    b=$(basename "$f" .c)
    case $b in *_neon|*_mips*|*_msa|*_sse41|*enc|*_enc|ssim|cost|huffman_encode_utils|bit_writer_utils|quant_levels_utils) continue;; esac
    x86_64-w64-mingw32-gcc -O2 -I. -c "$f" -o ../obj/$b.o
  done
  x86_64-w64-mingw32-ar rcs ../libwebpdecode.a ../obj/*.o
  cd ../..
fi
# 2) resources (icon, manifest, embedded calibration + POI data)
x86_64-w64-mingw32-windres res/app.rc -O coff -o res/app_res.o
LIBS="-lgdiplus -lwinhttp -lbcrypt -lcomdlg32 -lshell32 -lole32 -lgdi32 -luser32 -lshlwapi"
# 3) the app
x86_64-w64-mingw32-g++ -std=c++17 -O2 -municode -mwindows -static -s -Isrc src/app.cpp src/core.cpp src/net.cpp src/tests_core.cpp res/app_res.o -o dist_release/MiniMapQuest_TheIsle.exe third_party/libwebpdecode.a $LIBS
# 4) console test runner + optional live network test
x86_64-w64-mingw32-g++ -std=c++17 -O2 -static -s -Isrc src/core.cpp src/tests_core.cpp src/tests_main.cpp -o dist_release/mmq_isle_tests.exe -lbcrypt
x86_64-w64-mingw32-g++ -std=c++17 -O2 -municode -static -s -Isrc src/tests_net.cpp src/core.cpp src/net.cpp -o dist_release/mmq_isle_net_test.exe -lwinhttp -lbcrypt
ls -la dist_release
