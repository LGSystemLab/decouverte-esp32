"""Vérifications hors ligne après pio run -e usb -e ota. Aucun transfert."""
import hashlib
import json
import os
from pathlib import Path
import runpy
import struct
from unittest.mock import Mock, patch

root = Path(__file__).resolve().parents[1]
keys = json.loads((root / ".local/acces.json").read_text(encoding="utf-8"))
password = os.environ.get("ESP32_OTA_PASSWORD", keys["ota"])
digest = hashlib.md5(password.encode("ascii")).hexdigest().encode("ascii")
for name in ("usb", "ota"):
    folder = root / ".pio/build" / name
    table = (folder / "partitions.bin").read_bytes()
    parts = {}
    for offset in range(0, len(table), 32):
        magic, kind, subtype, start, size, label = struct.unpack_from("<HBBII16s", table, offset)
        if magic != 0x50AA:
            break
        parts[label.rstrip(b"\0").decode()] = (kind, subtype, start, size)
    # min_spiffs.csv sur 4 Mo. Le pilote LittleFS utilise la partition nommée spiffs.
    assert parts["otadata"] == (1, 0, 0xE000, 8 * 1024), name
    assert parts["app0"] == (0, 16, 0x10000, 1920 * 1024), name
    assert parts["app1"] == (0, 17, 0x1F0000, 1920 * 1024), name
    assert parts["spiffs"] == (1, 0x82, 0x3D0000, 128 * 1024), name
    image = (folder / "firmware.bin").read_bytes()
    assert len(image) <= min(parts[key][3] for key in ("app0", "app1"))
    for filename in ("index.html", "style.css", "app.js"):
        assert (root / "web" / filename).read_bytes() in image, filename
    assert digest in image and password.encode("ascii") not in image
    assert keys["ap_prefix"].encode("ascii") in image
    print(name, len(image), "octets - partitions, site intégré et empreinte OTA vérifiés")

# Exécuter uniquement la préparation des arguments de l'outil d'envoi.
env = Mock()
env.__getitem__ = Mock(return_value=str(root))
env.subst.return_value = "esp32-decouverte.local"
env.PioPlatform.return_value.get_package_dir.return_value = str(root)
env.VerboseAction.side_effect = lambda function, label: function
runpy.run_path(str(root / "scripts/ota.py"), init_globals={"env": env, "Import": lambda name: None})
send = env.Replace.call_args.kwargs["UPLOADCMD"]
with patch("importlib.util.spec_from_file_location"), patch("importlib.util.module_from_spec") as builder:
    uploader = builder.return_value
    uploader.main.return_value = 0
    assert send(["firmware.bin"], [], env) == 0
    args = uploader.main.call_args.args[0]
    assert "--debug" not in args and "--auth=" + password in args
    assert args[args.index("-i") + 1] == "esp32-decouverte.local"
    try:
        send(["littlefs.bin"], [], env)
    except ValueError:
        pass
    else:
        raise AssertionError("Une image LittleFS a été acceptée")
    assert uploader.main.call_count == 1
print("OK - préparation OTA simulée, aucune connexion réseau")
