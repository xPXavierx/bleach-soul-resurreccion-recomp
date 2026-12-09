"""Stage the pinned production frame-generation redistributables for the Windows installer."""
import argparse
import hashlib
from pathlib import Path
import shutil
from tempfile import NamedTemporaryFile
from urllib.request import urlopen
import zipfile

STREAMLINE = 'streamline-sdk-v2.14.16.zip'
AMD = 'amd_fidelityfx_framegeneration_dx12.dll'
INPUTS = {
    STREAMLINE: (
        'https://github.com/NVIDIA-RTX/Streamline/releases/download/v2.14.16/' + STREAMLINE,
        '32041e51db0cab709a271b72a352281b690c2abbd669a827809401a5dd23956b'),
    AMD: (
        'https://raw.githubusercontent.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK/v2.4.0/Kits/FidelityFX/signedbin/' + AMD,
        'e6843252f58b0341a0d80f6a20bc0d840643ee95bc48c22cac08745344577bb6'),
    'AMD-license.md': (
        'https://raw.githubusercontent.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK/v2.4.0/Kits/FidelityFX/docs/license.md',
        '32357259b965d6a8001e9e508ba60eda6034027c5923a7d226ffbaff813c2bfb'),
}
PLUGINS = ['sl.interposer.dll', 'sl.common.dll', 'sl.pcl.dll', 'sl.reflex.dll',
           'sl.dlss_g.dll', 'nvngx_dlssg.dll']

def check(path, expected):
    with path.open('rb') as source:
        if hashlib.file_digest(source, 'sha256').hexdigest() != expected:
            raise ValueError('Unexpected SHA-256 for ' + path.name)

def prepare(destination, cache):
    cache.mkdir(parents=True, exist_ok=True)
    for name, (url, expected) in INPUTS.items():
        path = cache / name
        if not path.exists():
            with NamedTemporaryFile(dir=cache, delete=False) as temp:
                partial = Path(temp.name)
            try:
                with urlopen(url, timeout=90) as response, partial.open('wb') as output:
                    shutil.copyfileobj(response, output)
                check(partial, expected)
                partial.replace(path)
            finally:
                partial.unlink(missing_ok=True)
        else:
            check(path, expected)
    destination.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(cache / STREAMLINE) as archive:
        members = {'bin/x64/' + name: name for name in PLUGINS}
        members.update({'license.txt': 'Streamline-license.txt', '3rd-party-licenses.md': 'Streamline-third-party.md',
                        'bin/x64/nvngx_dlss.license.txt': 'NGX-license.txt',
                        'bin/x64/reflex.license.txt': 'Reflex-license.txt'})
        for member, name in members.items():
            with archive.open(member) as source, (destination / name).open('wb') as output:
                shutil.copyfileobj(source, output)
    for name in [AMD, 'AMD-license.md']:
        shutil.copyfile(cache / name, destination / name)
    with (destination / 'SHA256SUMS.txt').open('w', encoding='ascii', newline='\n') as manifest:
        for name in [*PLUGINS, AMD]:
            with (destination / name).open('rb') as dll:
                manifest.write(f"{hashlib.file_digest(dll, 'sha256').hexdigest()}  {name}\n")

if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('destination', type=Path)
    parser.add_argument('cache', type=Path)
    args = parser.parse_args()
    prepare(args.destination, args.cache)

