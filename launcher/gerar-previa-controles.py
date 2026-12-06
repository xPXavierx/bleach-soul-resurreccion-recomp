"""Regenerate the launcher's Xbox/Nintendo preview from the runtime's renderer.
Usage on Windows: python gerar-previa-controles.py [path-to-mingw-clang]
The checked-in PNG is embedded at build time and requires no game assets.
"""
from pathlib import Path
import subprocess
import sys
import tempfile

from PIL import Image

launcher = Path(__file__).resolve().parent
video = launcher.parent / "ps3recomp/libs/video"
source = r"""
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <windows.h>
#include "bleach_pad_prompts.h"
volatile LONG g_pad_hardware_port0;
int main(void) {
    const int w=256, h=128;
    uint8_t* pixels=malloc(w*h*4);
    FILE* file=fopen("tiles.rgba","wb");
    if (!pixels || !file) return 1;
    for (int f=PROMPT_XBOX; f<=PROMPT_NINTENDO; ++f)
        for (int id=0; id<22; ++id) {
            if (!prompt_glyph(f, id, w, h, 4, pixels)) return 2;
            if (fwrite(pixels,4,w*h,file)!=w*h) return 3;
        }
    free(pixels);
    return fclose(file)!=0;
}
"""

if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as tmp:
        work = Path(tmp)
        (work / "preview.c").write_text(source, encoding="ascii")
        subprocess.run([sys.argv[1] if len(sys.argv)>1 else "gcc", "-O2", "-I", str(video),
                        "preview.c", "-o", "preview.exe", "-lgdi32", "-luser32", "-lm"], cwd=work, check=True)
        subprocess.run([str(work / "preview.exe")], cwd=work, check=True)
        w, h = 256, 128
        sheet = Image.new("RGBA", (4*w, 11*h))
        with (work / "tiles.rgba").open("rb") as fp:
            for i in range(44):
                tile = Image.frombytes("RGBA", (w,h), fp.read(w*h*4))
                sheet.paste(tile, (i%4*w,i//4*h))
        sheet.save(launcher / "previa-botoes.png", optimize=True)
