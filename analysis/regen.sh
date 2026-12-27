#!/bin/bash
# default.xbe -> nhl2k5/src/recomp/gen (after changing seed_functions.json or the lifter); then analysis/build.sh
set -e; cd "$(dirname "$0")/../xboxrecomp"; X=../game_files/default.xbe
[ -f ../game_files/default_analysis.json ] || ${PY:-python} -m tools.xbe_parser $X --json ../game_files/default_analysis.json > /dev/null
${PY:-python} -m tools.disasm $X --text-only --extra-sections "D3D,DSOUND,WMADEC,XGRPH,XNET,XONLINE,XPP,PSFD_I,PSFD_B,PSFD_P,PSFD00" --seed-functions ../analysis/seed_functions.json > ../analysis/disasm.log 2>&1
${PY:-python} -m tools.func_id $X > ../analysis/func_id.log 2>&1
${PY:-python} -m tools.abi_analysis $X > ../analysis/abi.log 2>&1
(cd ..; ${PY:-python} analysis/apply_xdk_names.py)
${PY:-python} -m tools.recomp $X --all --split 250 --gen-dir ../nhl2k5/src/recomp/gen --exclude-manual ../nhl2k5/src/d3d_hle.c > ../analysis/recomp.log 2>&1
