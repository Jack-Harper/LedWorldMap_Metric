# PlatformIO pre-script: for OTA uploads, take the password and hostname from
# LedWorldMap/secrets.h and config.h, so they are only set in one place.
import os
import re

Import("env")  # noqa: F821  (provided by PlatformIO)

if env.GetProjectOption("upload_protocol", "") == "espota":
    src = env.subst("$PROJECT_SRC_DIR")
    config_path = os.path.join(src, "config.h")
    secrets_path = os.path.join(src, "secrets.h")
    if not os.path.exists(secrets_path):
        secrets_path = os.path.join(src, "secrets.example.h")
    config = ""
    for p in (secrets_path, config_path):
        with open(p) as f:
            config += f.read() + "\n"

    def define(name):
        m = re.search(r'^#define\s+%s\s+"([^"]*)"' % name, config, re.M)
        return m.group(1) if m else ""

    password = define("OTA_PASSWORD")
    # To change the password over Wi-Fi, the upload must still use the one the
    # board has now:  LEDMAP_OTA_PASSWORD=old-password pio run -e ota -t upload
    current = os.environ.get("LEDMAP_OTA_PASSWORD")
    hostname = define("HOSTNAME") or "ledmap"
    if not password:
        print("Error: OTA_PASSWORD not found in", secrets_path)
        env.Exit(1)
    if password in ("change-me", "ledmap"):
        print("Warning: OTA_PASSWORD is still a default - change it in secrets.h.")

    env.Append(UPLOAD_FLAGS=["--auth=" + (current or password)])
    # --upload-port on the command line still wins
    if not env.subst("$UPLOAD_PORT"):
        env.Replace(UPLOAD_PORT=hostname + ".local")
