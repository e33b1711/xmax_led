# Passes the salted hash of the service PIN to the compiler (for platformio.ini).
# The PIN itself stays outside the repo. Without the file the service page is disabled.
import hashlib, os, re, sys
f = os.path.expanduser("~/.config/xmax_led/service-pin")
if os.path.exists(f):
    pin = open(f).read().strip()
    if not re.fullmatch(r"[0-9]{4,12}", pin):
        sys.exit(f"{f}: die PIN muss aus 4 bis 12 Ziffern bestehen")
    print(f'-DSERVICE_PIN_HASH=\\"{hashlib.sha256(("xmax_led|" + pin).encode()).hexdigest()}\\"')
