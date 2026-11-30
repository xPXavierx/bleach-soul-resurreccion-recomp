r"""Builds the controls tool (xinput1_4.dll + "Bleach Controls.exe") with LLVM-MinGW.

construir.py calls build() after BleachRecomp.exe, with the same toolchain, so the
player's bin\ gets both files. Standalone:

    python controls/build.py --toolchain <llvm-mingw>/bin --saida <bin dir>

Works with the Windows llvm-mingw (clang.exe, *-windres.exe) and the Linux/macOS
cross builds (x86_64-w64-mingw32-clang, x86_64-w64-mingw32-windres).
"""
import argparse, subprocess, sys, tempfile
from pathlib import Path

AQUI = Path(__file__).resolve().parent
CFLAGS = ['-O2', '-s', '-Wall', '-Wno-unused-function']


def _ferramenta(bin_dir, *nomes):
    for n in nomes:
        for f in (bin_dir / n, bin_dir / (n + '.exe')):
            if f.exists():
                return f
    raise FileNotFoundError('none of %s in %s' % (', '.join(nomes), bin_dir))


def build(toolchain, saida, log=print):
    toolchain, saida = Path(toolchain), Path(saida)
    cc = _ferramenta(toolchain, 'x86_64-w64-mingw32-clang', 'clang')
    rc = _ferramenta(toolchain, 'x86_64-w64-mingw32-windres', 'llvm-windres', 'windres')
    src, res = AQUI / 'src', AQUI / 'res'
    saida.mkdir(parents=True, exist_ok=True)
    alvo = ['--target=x86_64-w64-mingw32']
    with tempfile.TemporaryDirectory() as tmp:
        recurso = Path(tmp) / 'app.res.o'
        subprocess.run([str(rc), '-I' + str(res), str(res / 'app.rc'), '-O', 'coff', '-o', str(recurso)], check=True)
        subprocess.run([str(cc)] + alvo + CFLAGS + ['-shared', '-o', str(saida / 'xinput1_4.dll'),
                       str(src / 'xinput_proxy.c'), str(src / 'xinput1_4.def'),
                       '-luser32', '-lkernel32', '-lsetupapi', '-lhid'], check=True)
        subprocess.run([str(cc)] + alvo + CFLAGS + ['-municode', '-mwindows', '-o', str(saida / 'Bleach Controls.exe'),
                       str(src / 'config.c'), str(recurso),
                       '-luser32', '-lgdi32', '-lcomctl32', '-lshell32', '-lsetupapi', '-lhid'], check=True)
    log('controls: xinput1_4.dll + Bleach Controls.exe -> %s' % saida)


if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('--toolchain', type=Path, required=True, help='llvm-mingw bin directory')
    p.add_argument('--saida', type=Path, required=True, help='output directory (the game\'s bin)')
    a = p.parse_args()
    build(a.toolchain, a.saida)
