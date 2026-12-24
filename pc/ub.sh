#!/bin/bash
# ub.sh dir: a copy of the port in dir, built with checks for array bounds, shifts by 32 and more, division by 0, odd addresses and null pointers
cd "$(dirname "$(readlink -f "$0")")/.."; rsync -a --exclude build ./ $1/; cp -n build/*.txt $1/build/ 2>/dev/null
export XF="-fsanitize=array-bounds,shift-exponent,integer-divide-by-zero,alignment,null -fsanitize-minimal-runtime -fsanitize-recover=all -fno-sanitize-link-runtime"; $1/pc/go.sh
