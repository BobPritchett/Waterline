"""Package committed Waterline sources and clean PlatformIO outputs for GitHub Releases."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import subprocess
from tempfile import TemporaryDirectory
from zipfile import ZipFile, ZipInfo, ZIP_DEFLATED

import install

ROOT = Path(__file__).resolve().parents[2]
LIBS = 'SPI ESPmDNS Hash WiFi FS Wire Preferences WebServer Network'.split()


def git(*args):
    return subprocess.check_output(['git', *args], cwd=ROOT)


def digest(b):
    return hashlib.sha256(b).hexdigest()


def check(data, name):
    # This is a floor, not a substitute for a separate private-marker scan.
    forbidden = rb'(?i)(?:(?<![a-z])[a-z]:[\\/](?:users|code|temp|windows)[\\/]|/users/[^/]+/\.platformio|/home/[^/]+/\.platformio|-----BEGIN [A-Z ]*PRIVATE KEY|github_pat_|ghp_[\w]{30}|DialSession\.heatingSeed\s*=\s*\{)'
    if re.search(forbidden, data):
        raise ValueError(f'Check private paths or tokens in {name}')
    # Three matching machine-code bytes alone are not a printable drive path.
    if name.endswith('.bin') and re.search(rb'(?i)users[\\/]|\.platformio|[\\/]\.pio[\\/]|[a-z]:[\\/][ -~]{3}', data):
        raise ValueError(f'Local binary path in {name}')


def collect(public, folder, prefix, extensions):
    for path in sorted(folder.rglob('*')):
        if path.is_file() and (path.suffix in extensions or path.name in ('AUTHORS', 'LICENSE')):
            if path.is_symlink() or not path.resolve().is_relative_to(folder.resolve()):
                raise ValueError('Unexpected symlink in library')
            public[prefix + '/' + path.relative_to(folder).as_posix()] = path.read_bytes()


def materials(core, deps):
    if json.loads((core/'package.json').read_text())['version'] != '3.3.13':
        raise ValueError('Unexpected Arduino core')
    files = {}
    for name in git('ls-files', '-z').decode().strip('\0').split('\0'):
        path = Path(name)
        if (name in ('LICENSE', 'THIRD_PARTY_NOTICES.md', 'firmware/README.md',
                     'firmware/platformio.ini', 'firmware/partitions.csv',
                     'firmware/tools/public_paths.py', 'firmware/tools/prepare_sdk.py',
                     'firmware/tools/make_display_fonts.py', 'firmware/tools/backup.py',
                     'firmware/tools/status.py') or
                (name.startswith(('firmware/include/', 'firmware/src/', 'firmware/test/')) and
                 path.suffix in ('.h', '.inc', '.cpp')) or
                (name.startswith('licenses/') and path.suffix in ('.txt', '.md'))):
            files[name] = git('show', 'HEAD:' + name)
    for name in ('INSTALL.md', 'RELINK.md', 'install.py', 'requirements.txt'):
        files[name] = git('show', 'HEAD:firmware/tools/' + name)
    extensions = ('.cpp', '.h', '.c', '.hpp', '.S')
    for sub in ['cores/esp32', 'variants/esp32s3'] + [f'libraries/{n}/src' for n in LIBS]:
        collect(files, core/sub, 'libraries/Arduino-ESP32/' + sub, extensions)
    for n in LIBS:
        rel = f'libraries/{n}/library.properties'
        files['libraries/Arduino-ESP32/' + rel] = (core/rel).read_bytes()
    for name, version in [('Adafruit NeoPixel', '1.15.2'), ('ArduinoJson', '7.4.2')]:
        folder = deps / name
        if 'version=' + version not in (folder/'library.properties').read_text(encoding='utf8').splitlines():
            raise ValueError('Unexpected library version')
        for path in folder.iterdir():
            if path.is_file() and (path.suffix in extensions or path.name in ('COPYING', 'library.properties', 'LICENSE.txt')):
                files[f'libraries/{name}/{path.name}'] = path.read_bytes()
        if name == 'ArduinoJson':
            collect(files, folder/'src', 'libraries/ArduinoJson/src', extensions)
    for required in ('licenses/SDK.md', 'licenses/DISPLAY.md', 'licenses/Waterline-Bold-OFL.txt',
                     'libraries/Arduino-ESP32/cores/esp32/Arduino.h',
                     'libraries/Adafruit NeoPixel/Adafruit_NeoPixel.cpp'):
        if required not in files:
            raise ValueError('Missing source or notice ' + required)
    return files


def package(out, build, core):
    revision = git('rev-parse', 'HEAD').decode().strip()
    if git('status', '--porcelain'):
        raise ValueError('Commit and review the release sources first.')
    common = materials(core, build.parent / 'libdeps' / 'knob')
    version = re.search(rb'firmwareBuild\[\]="([^"]+)"', common['firmware/include/model.h'])[1].decode()
    for name, data in common.items():
        if name.startswith('firmware/'):
            fp = build.parent.parent / name[len('firmware/'):]
            if fp.read_bytes().replace(b'\r\n', b'\n') != data.replace(b'\r\n', b'\n'):
                raise ValueError('Build tree differs from tagged source ' + name)
    diag, knob = build/'diagnostic', build/'knob'
    images = {'waterline.bin': (knob/'firmware.bin').read_bytes(),
              'diagnostic.bin': (diag/'firmware.bin').read_bytes(),
              'boot_app0.bin': (core/'tools/partitions/boot_app0.bin').read_bytes()}
    for name in ('bootloader.bin', 'partitions.bin'):
        images[name] = (diag/name).read_bytes()
        if images[name] != (knob/name).read_bytes():
            raise ValueError('Boot files differ.')
    out.mkdir(parents=True, exist_ok=False)
    hashes = []
    for kind in ('first-install', 'update'):
        payload = images if kind == 'first-install' else {'waterline.bin': images['waterline.bin']}
        manifest = dict(model=install.MODEL, kind=kind, version=version, revision=revision,
                        sha256={n: digest(b) for n,b in payload.items()})
        files = common | payload | {'manifest.json': (json.dumps(manifest, indent=2)+'\n').encode()}
        filename = f'Waterline-{version[3:]}-{kind}.zip'
        archive = out / filename
        with ZipFile(archive, 'x') as z:
            for name, data in sorted(files.items()):
                check(data, name)
                z.writestr(ZipInfo(name), data, compress_type=ZIP_DEFLATED, compresslevel=9)
        with TemporaryDirectory(dir=out) as td, ZipFile(archive) as z:
            z.extractall(td)
            install.load(Path(td))
        hashes.append(f'{digest(archive.read_bytes())}  {filename}')
    (out/'SHA256SUMS.txt').write_text('\n'.join(hashes)+'\n', encoding='ascii', newline='\n')
    print('\n'.join(hashes))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--build', type=Path, required=True, help='Clean firmware/.pio/build folder')
    parser.add_argument('--core', type=Path, required=True, help='Arduino-ESP32 package directory')
    parser.add_argument('--out', type=Path, required=True, help='New directory outside the checkout')
    args = parser.parse_args()
    package(args.out.resolve(), args.build.resolve(), args.core.resolve())
