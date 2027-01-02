"""Exercise the normal macOS core loader with a disposable approval key."""

import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile


def sha256(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def make_signed_package(sd_card, dylib, signing_key):
    core_directory = sd_card / 'cores/2600'
    core = core_directory / '2600.core'
    launcher = core_directory / 'go2600.aqx'
    plugin = core_directory / 'emulator/macos-universal/2600.dylib'
    plugin.parent.mkdir(parents=True)
    (core_directory / 'roms').mkdir()
    core.write_text('Atari 2600 macOS emulator marker\n', encoding='utf-8')
    launcher.write_text('Atari 2600 approval test launcher\n', encoding='utf-8')
    shutil.copyfile(dylib, plugin)
    manifest = {
        'schemaVersion': 1,
        'core': core.name,
        'launcher': launcher.name,
        'pluginAbi': 1,
        'coreSha256': sha256(core),
        'launcherSha256': sha256(launcher),
        'plugins': {
            'macos-universal': {
                'path': 'macos-universal/2600.dylib',
                'sdWorkingDirectory': 'package',
                'sha256': sha256(plugin),
            }
        },
    }
    manifest_path = core_directory / 'emulator/plugin.json'
    signature = core_directory / 'emulator/plugin.sig'
    manifest_path.write_text(json.dumps(manifest) + '\n', encoding='utf-8')
    subprocess.run(
        ['openssl', 'dgst', '-sha256', '-sign', str(signing_key),
         '-out', str(signature), str(manifest_path)],
        check=True,
    )
    return plugin, signature


def check(emulator, sd_card, profile, description, expected):
    env = os.environ.copy()
    env.pop('AQPLUS_EMU_PLUGIN_DIR', None)
    env.pop('AQPLUS_EMU_PACKAGE_ROOT', None)
    env['AQPLUS_EMU_PROFILE'] = str(profile)
    result = subprocess.run(
        [str(emulator), '-u', str(sd_card), '-v', '/cores/2600/2600.core'],
        env=env, capture_output=True, text=True, timeout=30,
    )
    if (result.returncode == 0) != expected or result.returncode < 0:
        raise RuntimeError(f'{description}: unexpected exit code {result.returncode}\n'
                           f'{result.stdout}{result.stderr}')
    print(f'{description}: passed', flush=True)
    return result.stdout


def main():
    emulator, dylib, signing_key = (Path(arg).resolve(strict=True) for arg in sys.argv[1:])
    with tempfile.TemporaryDirectory(prefix='aqplus-mac-approval-') as temporary:
        root = Path(temporary)
        sd_card = root / 'SD card'
        plugin, signature = make_signed_package(sd_card, dylib, signing_key)

        empty_picker = check(emulator, sd_card, root / 'approved', 'Load approved core', expected=True)
        (sd_card / 'cores/2600/roms/Picker test.a26').write_bytes(bytes(1024))
        filled_picker = check(emulator, sd_card, root / 'picker', 'Read package cartridge directory', expected=True)
        empty_frame = next(line for line in empty_picker.splitlines() if line.startswith('Core frame checksum: '))
        filled_frame = next(line for line in filled_picker.splitlines() if line.startswith('Core frame checksum: '))
        if empty_frame == filled_frame:
            raise RuntimeError('The package cartridge did not appear in the selector.')

        signed_bytes = signature.read_bytes()
        signature.unlink()
        check(emulator, sd_card, root / 'unsigned', 'Reject unsigned core', expected=False)

        signature.write_bytes(signed_bytes)
        with plugin.open('ab') as modified:
            modified.write(b'changed since approval')
        check(emulator, sd_card, root / 'changed', 'Reject changed plug-in', expected=False)


if __name__ == '__main__':
    main()
