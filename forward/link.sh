#!/bin/bash
# link.sh: what a Mac program needs to call NVIDIA's Linux libraries through Jacket, from the names it imports.
#   link.sh OUT.o PATTERN "LINUX_LIBS" FILE...
# e.g. link.sh out/driver_add-fwd.o '^cu' libcuda.so.1 out/driver_add.o
# OUT.o gets one stub per name in FILE's imports that matches PATTERN (stubgen.sh); link it into the program with
#   -L$FWDLIB -ljacket-forward -Wl,-rpath,$FWDLIB
# libjacket-forward.dylib, the one forwarder per process, is built here into FWDLIB (default: the SDK's lib/); each
# call goes, registers as they are, to the function of that name in LINUX_LIBS, loaded by Jacket on the user's Mac.
set -euo pipefail
H=$(cd "$(dirname "$0")" && pwd)
out=$1; pat=$2; libs=$3; shift 3
L=${FWDLIB:-$(dirname "$H")/lib}; mkdir -p "$L" "$(dirname "$out")"
if [ ! -f "$L/libjacket-forward.dylib" ] || [ -n "$(find "$H" -newer "$L/libjacket-forward.dylib" -name '*.[chS]' | head -1)" ]; then
  t=$L/.fwd.$$; mkdir -p "$t"
  cc -c "$H/fwd.S" -o "$t/common.o"
  cc -g -O2 -Wall -fvisibility=hidden -I"$H" -c "$H/fwd.c" -o "$t/fwd.o"
  cc -dynamiclib -o "$t/lib.dylib" "$t/fwd.o" "$t/common.o" -lz -install_name @rpath/libjacket-forward.dylib
  codesign -s - -f "$t/lib.dylib" 2>/dev/null; mv "$t/lib.dylib" "$L/libjacket-forward.dylib"; rm -rf "$t"
fi
gen="${out%.o}-stubs.c"
bash "$H/stubgen.sh" "$gen" "$pat" "$libs" "$@"
cc -O2 -I"$H" -c "$gen" -o "$out"
echo "built $out (loads $libs)"
