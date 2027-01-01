#!/bin/sh
# strip-replay.sh -- stand-in render node for gds_sim: instead of running
# DOOM, copies a strip stream recorded earlier (doom -strip x0 x1
# -stripfile f) to the fd gds_sim gives with -stripfd.
#   gds_sim -framelog out.log -strips 0:80,... -- tests/strip-replay.sh DIR
# reads DIR/strip_<x0>_<x1>.bin
dir=$1; shift
x0= x1= fd=
while [ $# -gt 0 ]; do
  case $1 in
    -strip) x0=$2; x1=$3; shift 3;;
    -stripfd) fd=$2; shift 2;;
    *) shift;;
  esac
done
f=$dir/strip_${x0}_${x1}.bin
[ -f "$f" ] || { echo "strip-replay: no $f" >&2; exit 1; }
case $fd in 3) exec cat "$f" >&3;; *) echo "strip-replay: fd $fd unsupported" >&2; exit 1;; esac
