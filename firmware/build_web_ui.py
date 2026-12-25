# PlatformIO pre-script: puts the control page into the firmware.
#
# Joins LedWorldMap/src/web/ui/index.html with its stylesheet and scripts into
# one page, and writes it as web_ui.h into the build folder. web_server.h
# includes that file. To change the page, edit the files in ui/ and build again.
import os
import re

Import("env")  # noqa: F821  (provided by PlatformIO)

UI = os.path.join(env.subst("$PROJECT_SRC_DIR"), "src", "web", "ui")
OUT = os.path.join(env.subst("$BUILD_DIR"), "generated")


def read(name):
    with open(os.path.join(UI, name), encoding="utf-8") as f:
        return f.read()


page = read("index.html")
page = re.sub(r'<link rel="stylesheet" href="(.+?)">',
              lambda m: "<style>\n" + read(m.group(1)) + "</style>", page)
page = re.sub(r'<script src="(.+?)"></script>',
              lambda m: "<script>\n" + read(m.group(1)) + "</script>", page)

header = ("// Made by build_web_ui.py from src/web/ui/ - don't edit.\n"
          "#pragma once\n"
          "#include <pgmspace.h>\n\n"
          'static const char WEB_UI[] PROGMEM = R"rawliteral(' + page + ')rawliteral";\n')

os.makedirs(OUT, exist_ok=True)
with open(os.path.join(OUT, "web_ui.h"), "w", encoding="utf-8") as f:
    f.write(header)
env.Append(CPPPATH=[OUT])
