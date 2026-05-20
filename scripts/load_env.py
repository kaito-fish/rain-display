Import("env")
import os
import sys

REQUIRED_KEYS = ["YAHOO_APP_ID", "WIFI_SSID", "WIFI_PASS", "LATITUDE", "LONGITUDE"]

dotenv_path = os.path.join(env.subst("$PROJECT_DIR"), ".env")

if not os.path.isfile(dotenv_path):
    print("ERROR: .env not found. Copy .env.example to .env and fill in your values.")
    sys.exit(1)

defined_keys = set()

with open(dotenv_path) as f:
    for line in f:
        line = line.strip()
        if not line or line.startswith("#"):
            continue
        key, sep, value = line.partition("=")
        if not sep:
            continue
        key = key.strip()
        value = value.strip().strip('"').strip("'")
        defined_keys.add(key)
        try:
            float(value)
            env.Append(CPPDEFINES=[(key, value)])
        except ValueError:
            env.Append(CPPDEFINES=[(key, '\\"' + value.replace('"', '\\"') + '\\"')])

missing = [k for k in REQUIRED_KEYS if k not in defined_keys]
if missing:
    print("ERROR: .env に以下のキーが不足しています: " + ", ".join(missing))
    sys.exit(1)
