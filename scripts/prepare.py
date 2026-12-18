"""Créer une paire de secrets locaux commune aux deux environnements."""
import hashlib
import json
import os
from pathlib import Path
import re
import secrets

Import("env")

root = Path(env["PROJECT_DIR"])
local = root / ".local" / "acces.json"
local.parent.mkdir(exist_ok=True)
if not local.exists():
    with local.open("x", encoding="utf-8") as stream:
        json.dump({"ap_prefix": secrets.token_hex(7), "ota": secrets.token_hex(16)},
                  stream, indent=2)
    print("Accès créés dans .local/acces.json. Conserver ce fichier privé.")

keys = json.loads(local.read_text(encoding="utf-8"))
prefix = keys["ap_prefix"]
password = os.environ.get("ESP32_OTA_PASSWORD", keys["ota"])
if not re.fullmatch(r"[a-zA-Z0-9_-]{12,40}", prefix) or not re.fullmatch(r"[!-~]{16,63}", password):
    raise ValueError("Vérifier .local/acces.json ou ESP32_OTA_PASSWORD (16 à 63 caractères ASCII sans espace).")

# ArduinoOTA 2.0.17 attend l'empreinte MD5 pour son protocole d'authentification.
digest = hashlib.md5(password.encode("ascii")).hexdigest()
header = root / "include" / "DeviceSecrets.h"
header.parent.mkdir(exist_ok=True)
body = ('#pragma once\n'
        f'#define DEVICE_AP_PREFIX "{prefix}"\n'
        f'#define DEVICE_OTA_HASH "{digest}"\n')
if not header.exists() or header.read_text(encoding="ascii") != body:
    header.write_text(body, encoding="ascii")
