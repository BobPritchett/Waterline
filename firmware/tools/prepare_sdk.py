"""Short-path workaround for Windows without global long-path support."""
import hashlib
from pathlib import Path
import shutil
import subprocess
import sys
import urllib.request

BASE = Path(__file__).resolve().parents[2]
SDK = BASE / 'local' / 'sdk'
OVERRIDE = BASE / 'firmware' / 'platformio.local.ini'
URL = 'https://github.com/espressif/arduino-esp32/releases/download/3.3.13/esp32-core-3.3.13-libs.tar.xz'
DIGEST = '98c080079485bbbd5147541de4f0750f7e565252b71d1dc1fb5281a4e11d7144'


def main():
    if SDK.exists() or OVERRIDE.exists():
        sys.exit('SDK or platformio.local.ini exists. Leave it intact and verify the existing version.')
    SDK.parent.mkdir(exist_ok=True)
    if len(sys.argv) > 1:
        archive = Path(sys.argv[1])
    else:
        archive = SDK.parent / 'esp32-core-3.3.13-libs.tar.xz'
        if not archive.exists():
            with urllib.request.urlopen(URL, timeout=120) as response, archive.open('xb') as out:
                shutil.copyfileobj(response, out)
    with archive.open('rb') as f:
        if hashlib.file_digest(f, 'sha256').hexdigest() != DIGEST:
            sys.exit('Unexpected SDK checksum')
    SDK.mkdir()
    subprocess.run(['tar', '-xf', str(archive), '-C', str(SDK), '--strip-components', '1',
                    '--exclude', '*/espressif__esp_matter/*',
                    'esp32-arduino-libs/package.json', 'esp32-arduino-libs/esp32s3'], check=True)
    OVERRIDE.write_text('[env:knob]\nplatform_packages =\n'
                        '    framework-arduinoespressif32-libs @ symlink://../local/sdk\n')


if __name__ == '__main__':
    main()
