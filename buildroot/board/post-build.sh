#!/bin/sh
# Buildroot post-build (runs on the build machine, $1 = target dir): keep the build
# machine's identity out of the image. Compilers record source paths (assert messages,
# __FILE__), which start with the builder's home folder; each such path is overwritten
# with a same-length placeholder so binaries keep their layout. gdb helper scripts are
# not needed on the console.
set -e
T="$1"
find "$T" -name '*-gdb.py' -delete
H="${HOME%/}"
[ -n "$H" ] && [ "$H" != "/" ] || exit 0
R=$(printf '%s' "$H" | sed 's#[^/]#_#g')            # /home/name -> /____/____
grep -rlaF "$H" "$T" 2>/dev/null | while read -r f; do
  [ -L "$f" ] && continue
  H="$H" R="$R" perl -pi -e 'BEGIN { $h = quotemeta($ENV{H}); $r = $ENV{R} } s/$h/$r/g' "$f"
done
