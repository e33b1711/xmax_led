#!/usr/bin/env bash
# Rendert die Räuchermännchen-Figur als freigestelltes PNG.
# Aufruf: render.sh ziel.png [w=1400&h=1600&spp=800&yaw=.2 ...]
set -euo pipefail
D=$(cd "$(dirname "$0")" && pwd); T=$(mktemp); trap 'rm -f "$T"' EXIT
export __NV_PRIME_RENDER_OFFLOAD=1 __EGL_VENDOR_LIBRARY_FILENAMES=${EGLV:-/usr/share/glvnd/egl_vendor.d/10_nvidia.json}
"${CHROME:-google-chrome}" --headless=new --ignore-gpu-blocklist --enable-gpu ${ANGLE:---use-angle=gl-egl} --disable-gpu-watchdog --timeout=300000 \
  --dump-dom "file://$D/render.html?${2:-w=1400&h=1600&spp=800}" 2>/dev/null >"$T"
python3 - "$T" "$1" <<'PY'
import sys,re,base64
s=open(sys.argv[1]).read();m=re.search(r'base64,([^:]+):END',s)
print(re.sub(r'DATA:.*','',re.search(r'<pre[^>]*>(.*?)</pre>',s,re.S).group(1),flags=re.S)[:1500])
if not m: sys.exit(1)
open(sys.argv[2],'wb').write(base64.b64decode(m.group(1)))
PY
