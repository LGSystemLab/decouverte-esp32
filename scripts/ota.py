"""Appeler l'outil fourni avec Arduino sans passer le secret dans la commande."""
import importlib.util
import json
import os
from pathlib import Path

Import("env")


def send_program(source, target, env):
    if Path(str(source[0])).name != "firmware.bin":
        raise ValueError("Le transfert OTA est réservé au programme, pas à l’image LittleFS.")
    tools = Path(env.PioPlatform().get_package_dir("framework-arduinoespressif32")) / "tools"
    spec = importlib.util.spec_from_file_location("espota_local", tools / "espota.py")
    uploader = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(uploader)
    path = Path(env["PROJECT_DIR"]) / ".local" / "acces.json"
    password = os.environ.get("ESP32_OTA_PASSWORD", json.loads(path.read_text(encoding="utf-8"))["ota"])
    return uploader.main(["-i", env.subst("$UPLOAD_PORT"), "-f", str(source[0]),
                          "--progress", "--auth=" + password])


env.Replace(UPLOADCMD=env.VerboseAction(send_program, "Envoi du programme par Wi-Fi vers $UPLOAD_PORT"))
