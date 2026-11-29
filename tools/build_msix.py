"""Build the Store MSIX and, optionally, an unsigned Windows 11 test package."""
import argparse
import hashlib
import os
from pathlib import Path
import re
import shutil
import struct
import subprocess
import sys
import xml.etree.ElementTree as ET
import zipfile

import build
import msix_zip
import resources
import verify

ROOT = resources.ROOT
NS = {'f': 'http://schemas.microsoft.com/appx/manifest/foundation/windows10',
      'uap': 'http://schemas.microsoft.com/appx/manifest/uap/windows10',
      'uap3': 'http://schemas.microsoft.com/appx/manifest/uap/windows10/3',
      'uap7': 'http://schemas.microsoft.com/appx/manifest/uap/windows10/7',
      'desktop': 'http://schemas.microsoft.com/appx/manifest/desktop/windows10'}
IDENTITY = 'TsangGaming.EdgeIsland'
PUBLISHER = 'CN=519D7D56-0B43-4900-B8E9-3537D891A7FF'
TEST_IDENTITY = IDENTITY + '.LocalTest'
TEST_PUBLISHER = 'CN=Edge Island Local Test, OID.2.25.311729368913984317654407730594956997722=1'
LOGOS = {'StoreLogo.png': 50, 'Square150x150Logo.png': 150, 'Square44x44Logo.png': 44}


def checked(cmd, env=None, cwd=None):
    subprocess.run([str(x) for x in cmd], env=env, cwd=cwd, check=True)


def sdk_tool(name, env):
    sdk = Path(env['WINDOWSSDKDIR'])
    preferred = sdk / 'bin' / env['WINDOWSSDKVERSION'].strip('\\/') / 'x64' / name
    if preferred.is_file():
        return preferred
    for path in sorted((sdk / 'bin').glob('*/x64/' + name), reverse=True):
        if path.is_file():
            return path
    raise RuntimeError(f'Windows SDK tool not found: {name}')


def validate_manifest(data, local_test):
    root = ET.fromstring(data)
    identity = root.find('f:Identity', NS)
    assert identity.attrib == {'Name': TEST_IDENTITY if local_test else IDENTITY,
                                'Publisher': TEST_PUBLISHER if local_test else PUBLISHER,
                                'Version': resources.VERSION, 'ProcessorArchitecture': 'x64'}, identity.attrib
    assert resources.VERSION.endswith('.0'), 'Store reserves the fourth version component'
    assert root.findtext('f:Properties/f:PublisherDisplayName', namespaces=NS) == 'TsangGaming'
    task = root.find('.//desktop:StartupTask', NS)
    assert task.get('TaskId') == 'EdgeIslandStartup' and task.get('Enabled') == 'false'
    app = root.find('f:Applications/f:Application', NS)
    assert app.get('Executable') == 'EdgeIsland.exe' and app.get('Id') == 'EdgeIsland'
    assert root.find('f:Capabilities/uap3:Capability', NS).get('Name') == 'userNotificationListener'
    assert root.find('f:Capabilities/uap7:Capability', NS).get('Name') == 'globalMediaControl'


def png_size(data):
    assert data[:8] == b'\x89PNG\r\n\x1a\n' and data[12:16] == b'IHDR'
    return struct.unpack('>II', data[16:24])


def verify_package(package, exe, local_test):
    with zipfile.ZipFile(package) as z:
        assert z.testzip() is None, 'Corrupted MSIX ZIP member'
        names = set(z.namelist())
        validate_manifest(z.read('AppxManifest.xml'), local_test)
        assert z.read('EdgeIsland.exe') == exe.read_bytes(), 'Packaged executable differs from build'
        assert {'AppxManifest.xml', 'AppxBlockMap.xml', 'EdgeIsland.exe', 'LICENSE', 'PRIVACY.md'} <= names
        assert 'AppxSignature.p7x' not in names, 'Submission artifact expected to be unsigned'
        assert not any(n.lower().endswith(('setup.exe', 'uninstall.exe')) for n in names)
        for logo, size in LOGOS.items():
            assert png_size(z.read('Assets/' + logo)) == (size, size)
    msix_zip.verify_blocks(package)
    print(f'{package.name}: verified identity, version, startup, assets, payload, and block hashes.')


def compile_app(exe, obj, tcc=None, tcc_root=None):
    source = ROOT / 'packaging/msix'
    files = [ROOT / path for path in build.SOURCES['app'] if path != 'src/startup.c']
    files += [source / 'startup_store.c', source / 'windows_notices.c']
    if tcc:
        res = obj / 'resources.o'
        res.write_bytes(resources.coff(resources.items('app', None)))
        imports = build.tcc_imports(obj / 'imports')
        build.compile_tcc(tcc, tcc_root, exe, files, res, imports, obj,
                          ['EDGE_STORE_MSIX=1', 'EDGE_SIGNING_CANDIDATE=1'])
        return None
    env = build.msvc_environment()
    compiler = shutil.which('cl.exe', path=env.get('PATH'))
    if not compiler:
        raise RuntimeError('MSVC compiler not found')
    res = obj / 'resources.res'
    res.write_bytes(resources.res(resources.items('app', None)))
    checked([compiler, '/nologo', '/TC', '/std:c11', '/utf-8', '/O2', '/W3', '/MT', '/GS', '/guard:cf',
             '/D_CRT_SECURE_NO_WARNINGS', '/DUNICODE', '/D_UNICODE', '/DEDGE_STORE_MSIX=1',
             '/DEDGE_SIGNING_CANDIDATE=1', *files, '/link', res, '/SUBSYSTEM:WINDOWS,10.00', '/MACHINE:X64',
             '/NXCOMPAT', '/DYNAMICBASE', '/HIGHENTROPYVA', '/GUARD:CF', '/OPT:REF', '/OPT:ICF', '/Brepro',
             '/INCREMENTAL:NO', '/MANIFEST:NO', '/OUT:' + str(exe), *[x + '.lib' for x in build.SDK_LIBS]], env, obj)
    return env


def manifest_for(local_test):
    manifest = (ROOT / 'packaging/msix/AppxManifest.xml').read_text(encoding='utf-8')
    manifest = re.sub(r'(<Identity[^>]+\bVersion=")[^"]+(")', rf'\g<1>{resources.VERSION}\2', manifest, count=1)
    if local_test:
        manifest = manifest.replace(f'Name="{IDENTITY}"', f'Name="{TEST_IDENTITY}"', 1)
        manifest = manifest.replace(f'Publisher="{PUBLISHER}"', f'Publisher="{TEST_PUBLISHER}"', 1)
        manifest = manifest.replace('DisplayName="EdgeIsland"', 'DisplayName="EdgeIsland Local Test"')
        manifest = manifest.replace('<DisplayName>EdgeIsland</DisplayName>', '<DisplayName>EdgeIsland Local Test</DisplayName>')
    validate_manifest(manifest, local_test)
    return manifest


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--out', type=Path, default=ROOT / 'build/store')
    p.add_argument('--with-local-test', action='store_true', help='Also build the separate unsigned local test identity')
    p.add_argument('--tcc', type=Path, help='Linux x86_64-win32-tcc cross compiler')
    p.add_argument('--tcc-root', type=Path, help='Matching TinyCC source tree')
    args = p.parse_args()
    if bool(args.tcc) != bool(args.tcc_root):
        p.error('Specify both TinyCC options together')
    out = args.out.resolve()
    source = ROOT / 'packaging/msix'
    stage = out / 'package'
    obj = out / 'objects'
    if stage.exists():
        shutil.rmtree(stage)
    stage.mkdir(parents=True)
    obj.mkdir(parents=True, exist_ok=True)
    exe = stage / 'EdgeIsland.exe'
    env = compile_app(exe, obj, args.tcc, args.tcc_root)
    verify.check(exe.read_bytes(), 'app', False)
    shutil.copytree(source / 'Assets', stage / 'Assets')
    shutil.copyfile(ROOT / 'LICENSE', stage / 'LICENSE')
    shutil.copyfile(ROOT / 'docs/PRIVACY-STORE.md', stage / 'PRIVACY.md')
    sums = []
    for local_test in ([False, True] if args.with_local_test else [False]):
        kind = 'LOCAL-TEST' if local_test else 'STORE'
        package = out / f'EdgeIsland-{resources.VERSION}-x64-{kind}.msix'
        (stage / 'AppxManifest.xml').write_text(manifest_for(local_test), encoding='utf-8')
        if env:
            checked([sdk_tool('MakeAppx.exe', env), 'pack', '/d', stage, '/p', package, '/o'], env)
        else:
            msix_zip.pack(stage, package)
        verify_package(package, exe, local_test)
        sums.append(f'{hashlib.sha256(package.read_bytes()).hexdigest()}  {package.name}')
    (out / 'SHA256SUMS.txt').write_text('\n'.join(sums) + '\n', encoding='ascii')


if __name__ == '__main__':
    try:
        main()
    except (OSError, RuntimeError, subprocess.CalledProcessError, AssertionError, KeyError, ValueError) as error:
        sys.exit(f'MSIX build failed: {error}')
