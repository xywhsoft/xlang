"""Assemble the qualified local packages without updating an installed runtime."""

import argparse
from contextlib import contextmanager
import hashlib
import json
import re
from pathlib import Path, PurePosixPath, PureWindowsPath
import tarfile
import tempfile
import zipfile

if __package__:
    from .libusb_storage_evidence import INQUIRY_SOURCE, verify_inquiry
    from .check_extlib_parity_progress import PACKAGES, PLATFORMS, ROOT, verify, xlang_cases
else:
    from libusb_storage_evidence import INQUIRY_SOURCE, verify_inquiry
    from check_extlib_parity_progress import PACKAGES, PLATFORMS, ROOT, verify, xlang_cases


def digest(data):
    return hashlib.sha256(data).hexdigest()


def file_hash(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def save(path, value):
    with path.open('x', encoding='utf-8', newline='\n') as out:
        json.dump(value, out, indent=2, sort_keys=True, ensure_ascii=False)
        out.write('\n')


def safe_name(name):
    pieces = name.split('/')
    if (not name or '\\' in name or ':' in name or '\0' in name or
            any(part in ('', '.', '..') or part.rstrip('. ') != part or
                PureWindowsPath(part).is_reserved() for part in pieces)):
        raise ValueError(f'Invalid package filename {name!r}')
    return name


def check_names(names):
    seen = set()
    for name in names:
        normalized = safe_name(name).casefold()
        if normalized in seen:
            raise ValueError(f'Duplicate package member {name!r}')
        seen.add(normalized)


@contextmanager
def package_source(path, name):
    if path.is_dir():
        files = {}
        for source in path.rglob('*'):
            if source.is_symlink() or not source.resolve().is_relative_to(path):
                raise ValueError(f'Unexpected link in {path}')
            if source.is_file():
                files[source.relative_to(path).as_posix()] = source
        check_names(files)
        yield files, lambda member: files[member].read_bytes()
        return
    with tarfile.open(path) as archive:
        roots = [item.name.removesuffix('xlang.package.json') for item in archive
                 if item.isfile() and item.name.endswith(f'/{name}/xlang.package.json')]
        if len(roots) != 1:
            raise ValueError(f'Expected a unique package {name} in {path}')
        prefix = roots[0]
        members = [entry for entry in archive if entry.name.startswith(prefix) and not entry.isdir()]
        if not all(entry.isfile() for entry in members):
            raise ValueError(f'Unsupported link or device in {path}')
        check_names(entry.name[len(prefix):] for entry in members)
        files = {entry.name[len(prefix):]: entry for entry in members}

        def read(member):
            with archive.extractfile(files[member]) as stream:
                return stream.read()

        yield files, read


def check_test_programs(name, platform, suite, primary, declared, files, hashes, read):
    """A manifest and a successful run of an older checker can both omit a new main."""
    passed = set(primary)
    if name == 'leveldb' and 'providers' in suite:
        provider = suite['providers']
        if (provider.get('manifest_sha256') != hashes['xlang.package.json'] or
                not all(provider.get(key) is True for key in ('check', 'jit', 'aot'))):
            raise ValueError('Incomplete LevelDB provider test evidence')
        if 'leveldb_providers.xl' in provider['input_sha256']:
            passed.add('test/leveldb_providers.xl')
    if name == 'webview' and 'host' in suite:
        host = suite['host']
        if host.get('manifest_sha256') != hashes['xlang.package.json']:
            raise ValueError('WebView host evidence uses a different package')
        host_cases = xlang_cases({platform: host}, name, platform)
        if not host_cases <= host['inputs'].keys():
            raise ValueError('Missing WebView host test inputs')
        for path, sha in host['inputs'].items():
            if hashes.setdefault(path, sha) != sha:
                raise ValueError(f'Conflicting WebView host evidence for {path}')
        # The combined WebView list must also cover the independently run host programs.
        if not host_cases <= passed:
            raise ValueError('Missing WebView host tests in combined results')
    if name == 'libusb':
        passed.update(suite['fixture']['cases'])
        passed.update(suite.get('qemu', {}).get('cases', []))

    required = {p for p in declared if p.startswith('test/') and p.endswith('.xl')}
    # These device probes also ship on machines without the matching QEMU device.
    # An unselected probe is never counted as a pass. Any explicitly declared
    # or selected probe must still have both its hash and its run evidence.
    optional = {'test/qemu_audio.xl', 'test/qemu_tablet.xl', 'test/qemu_hotplug.xl'} if name == 'libusb' else set()
    for path in files:
        if not path.startswith('test/') or not path.endswith('.xl'):
            continue
        if path in optional and path not in passed:
            continue
        if re.search(r'(?m)^[ \t]*(?:export[ \t]+)?func[ \t]+main\s*\(', read(path).decode('utf-8-sig')):
            required.add(path)
    missing = required - (passed & hashes.keys())
    if missing:
        raise ValueError(f'Missing test evidence for {platform}/{name}: {sorted(missing)}')


def verified_hashes(name, platform, entry, report, files, read):
    suite = report['qualification'][platform]
    evidence = suite['standard' if name == 'webview' else 'receipt']
    hashes = {'xlang.package.json': evidence['manifest_sha256']}
    if digest(read('xlang.package.json')) != hashes['xlang.package.json']:
        raise ValueError(f'Manifest changed for {platform}/{name}')
    manifest = json.loads(read('xlang.package.json'))
    native = manifest['native']
    if (manifest['name'], manifest['version'], native['platform']) != (name, entry['version'], platform):
        raise ValueError(f'Wrong candidate identity for {platform}/{name}')
    for key in ('source_sha256', 'resource_sha256', 'fixture_sha256', 'header_sha256', 'native_sha256'):
        for member, expected in evidence.get(key, {}).items():
            relative = ('native/' if key == 'native_sha256' else '') + member
            if hashes.setdefault(relative, expected) != expected:
                raise ValueError(f'Conflicting evidence for {name}/{relative}')
    library = 'native/' + native['loadName']
    if name == 'yaml':
        hashes[library] = evidence['backend_sha256']
    if hashes[library] != native['sha256']:
        raise ValueError(f'Native library mismatch for {name}')
    if 'providers' in suite:
        for filename, value in suite['providers']['input_sha256'].items():
            if hashes.setdefault('test/' + filename, value) != value:
                raise ValueError(f'Conflicting provider hash for {filename}')
    if name == 'libusb':
        fixture = suite['fixture']
        if not all(fixture[mode] is True for mode in ('check', 'jit', 'aot')):
            raise ValueError('The simulated USB examples have not passed all three modes')
        for member, expected in fixture['source_sha256'].items():
            if hashes.setdefault(member, expected) != expected:
                raise ValueError(f'Conflicting simulated USB hash for {member}')
        if 'test/storage_fixture.h' in files or 'storageInquiry' in fixture:
            required = {'test/storage_fixture.h', 'test/descriptor_fixture.c', INQUIRY_SOURCE}
            if not required <= fixture['source_sha256'].keys():
                raise ValueError('Missing USB storage fixture input hashes')
            verify_inquiry(fixture.get('storageInquiry'), hashes[INQUIRY_SOURCE])
        if 'storageGuard' in suite:
            guard = suite['storageGuard']
            storage_case = INQUIRY_SOURCE
            if (platform != 'win_x64' or guard['scope'] != 'storage-startup-only' or
                    guard['cases'] != [storage_case] or
                    not all(guard[mode] is True for mode in ('check', 'jit', 'aot'))):
                raise ValueError('Incomplete Windows USB storage startup check')
            required = {storage_case, 'xlang.package.json', 'native/xlang_libusb.dll', 'native/libusb-1.0.dll'}
            guest = report['qualification']['linux_x64'].get('qemu', {})
            if (not required <= guard['sha256'].keys() or storage_case not in guest.get('cases', []) or
                    guest.get('storage', {}).get('serial') != 'XLANG-LAB-01' or
                    not all(guest.get(mode) is True for mode in ('check', 'jit', 'aot')) or
                    guard['sha256'][storage_case] != guest.get('sha256', {}).get(storage_case)):
                raise ValueError('Missing matching Linux USB storage inquiry evidence')
            for member, expected in guard['sha256'].items():
                if member != storage_case and hashes.get(member) != expected:
                    raise ValueError(f'Conflicting USB storage startup hash for {member}')
                if hashes.setdefault(member, expected) != expected:
                    raise ValueError(f'Conflicting USB storage example hash for {member}')
        if 'qemu' in suite:
            guest = suite['qemu']
            guest_cases = guest['cases']
            if platform != 'linux_x64' or not all(guest[mode] is True for mode in ('check', 'jit', 'aot')):
                raise ValueError('Incomplete Linux QEMU USB tests')
            if not guest_cases or len(guest_cases) != len(set(guest_cases)):
                raise ValueError('Missing or duplicate QEMU USB cases')
            required = set(guest_cases) | {'xlang.package.json', 'native/libxlang_libusb.so', 'native/libusb-1.0.so.0'}
            if not required <= guest['sha256'].keys():
                raise ValueError('Missing QEMU USB input hashes')
            for member, expected in guest['sha256'].items():
                if hashes.setdefault(member, expected) != expected:
                    raise ValueError(f'Conflicting QEMU USB hash for {member}')
    # A bare Win32 import library is resolved by the toolchain. File links
    # and runtime loadlibs must still be present in the verified package.
    system_links = {'user32'} if (name, platform) == ('sciter', 'win_x64') else set()
    covered = set(manifest['artifact']['xlSources'] + manifest['loadlibs'])
    covered.update(set(manifest['links']) - system_links)
    covered.update(member for member in files if member.startswith(('src/', 'include/', 'native/', 'resources/')))
    if covered - hashes.keys():
        raise ValueError(f'Unverified package code in {name}: {sorted(covered - hashes.keys())}')
    primary = xlang_cases(report, name, platform)
    declared = set(manifest['coverage']['tests'])
    check_test_programs(name, platform, suite, primary, declared, files, hashes, read)
    required = declared | primary | hashes.keys()
    if required - files.keys():
        raise ValueError(f'Missing files in {name}: {sorted(required - files.keys())}')
    return hashes


def examples_for(name, platform, report, members, checked, read):
    main = xlang_cases(report, name, platform)
    simulated = set()
    guest = set()
    startup = set()
    if name == 'libusb':
        usb = report['qualification'][platform]
        fixture = usb['fixture']
        simulated.update(fixture['cases'])
        if INQUIRY_SOURCE in simulated:
            raise ValueError('Storage queries require separate inquiry evidence')
        if 'storageInquiry' in fixture:
            verify_inquiry(fixture['storageInquiry'], fixture['source_sha256'].get(INQUIRY_SOURCE))
            simulated.add(INQUIRY_SOURCE)
        guest.update(usb.get('qemu', {}).get('cases', []))
        startup.update(usb.get('storageGuard', {}).get('cases', []))
    examples = {}
    for path in sorted(members):
        if not PurePosixPath(path).match('examples/*.xl'):
            continue
        if path not in checked or path not in main | simulated | guest | startup:
            raise ValueError(f'Example missing test evidence for {name}/{path}')
        text = read(path).decode('utf-8-sig')
        suite = 'main' if path in main else 'simulated-usb'
        if path in guest:
            suite = 'simulated-usb+qemu' if path in simulated else 'qemu'
            if path == INQUIRY_SOURCE:
                if usb['qemu'].get('storage', {}).get('serial') != 'XLANG-LAB-01':
                    raise ValueError('Missing isolated QEMU storage fixture')
                suite = 'qemu-storage'
        elif path in startup and path not in simulated:
            suite = 'storage-startup-only'
        examples[path] = {
            'suite': suite,
            'environment': sorted(set(re.findall(r'\benv\.get\(\s*"([A-Za-z0-9_]+)"', text))),
        }
    if not examples:
        raise ValueError(f'No examples found for {name}')
    return examples


def example_index(path, platform, packages):
    lines = [f'# xlang 扩展库范例 · {platform}', '',
             '这是本地候选包。将 XLANG_PACKAGE_PATH 指向同级 extlibs 目录，使用匹配的 xl 运行范例。',
             '表中列出的环境变量来自范例对 env.get 的直接调用。默认值、资源和服务准备步骤请参见各包说明。',
             '数据库和队列范例应使用独立测试实例及临时目录。USB 模拟用例不能证明真实硬件已通过验收。',
             '', '## 运行示例', '']
    if platform == 'win_x64':
        lines.extend(['\x60\x60\x60powershell', '$env:XLANG_PACKAGE_PATH = (Resolve-Path ./extlibs).Path',
                      'xl.exe run ./extlibs/yaml/examples/manifests.xl', '\x60\x60\x60', ''])
    else:
        lines.extend(['\x60\x60\x60bash', 'XLANG_PACKAGE_PATH="$PWD/extlibs" xl run ./extlibs/yaml/examples/manifests.xl',
                      '\x60\x60\x60', ''])
    for name, examples in sorted(packages.items()):
        lines.extend([f'## [{name}](extlibs/{name}/README.md)', '',
                      '| 范例 | 验收套件 | 环境变量 |', '| --- | --- | --- |'])
        for relative, info in examples.items():
            suite = {'main': '主套件', 'simulated-usb': 'USB 模拟设备', 'qemu': 'QEMU 数位板',
                     'qemu-storage': 'QEMU 只读磁盘查询',
                     'storage-startup-only': '仅验证未指定 QEMU 时退出，磁盘查询见 Linux 包',
                     'simulated-usb+qemu': 'USB 模拟设备及 QEMU 数位板'}[info['suite']]
            variables = '、'.join(f'\x60{key}\x60' for key in info['environment']) or '—'
            lines.append(f'| [{PurePosixPath(relative).stem}](extlibs/{name}/{relative}) | {suite} | {variables} |')
        lines.append('')
    path.write_text('\n'.join(lines), encoding='utf-8', newline='\n')


def archive_file(archive, name, data):
    meta = zipfile.ZipInfo(name, date_time=(1980, 1, 1, 0, 0, 0))
    meta.create_system = 3
    meta.external_attr = 0o100644 << 16
    archive.writestr(meta, data, compress_type=zipfile.ZIP_DEFLATED)


def verify_bundle(root):
    receipt = json.loads((root / 'receipt.json').read_bytes())
    index = root / 'files.json'
    if file_hash(index) != receipt['fileIndexSha256']:
        raise ValueError('File index mismatch')
    files = json.loads(index.read_bytes())
    if set(files) != set(PLATFORMS) or set(receipt['packages']) != PACKAGES:
        raise ValueError('Incomplete package set')
    for platform in PLATFORMS:
        info = receipt['archives'][platform]
        archive = root / safe_name(info['file'])
        if file_hash(archive) != info['sha256']:
            raise ValueError(f'Archive changed for {platform}')
        expected = files[platform]
        folder = root / platform
        actual = {p.relative_to(folder).as_posix() for p in folder.rglob('*') if p.is_file()}
        with zipfile.ZipFile(archive) as bundle:
            check_names(bundle.namelist())
            if actual != expected.keys() or set(bundle.namelist()) != expected.keys():
                raise ValueError(f'Package layout changed for {platform}')
            for name in PACKAGES:
                manifest = f'extlibs/{name}/xlang.package.json'
                if expected[manifest] != receipt['packages'][name][platform]['manifestSha256']:
                    raise ValueError(f'Manifest digest mismatch for {platform}/{name}')
            for name, sha in expected.items():
                if file_hash(folder / name) != sha or digest(bundle.read(name)) != sha:
                    raise ValueError(f'Content changed for {platform}/{name}')
    return receipt


def assemble(inputs, destination):
    progress = verify()
    roots = json.loads(inputs.read_bytes())
    if set(roots) != set(PLATFORMS) or any(set(roots[p]) != PACKAGES for p in PLATFORMS):
        raise ValueError('Provide input package directories or tar archives for every target')
    if destination.exists() or destination.is_relative_to((ROOT / 'release').resolve()):
        raise ValueError('Choose a new candidate directory outside release/')
    destination.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=destination.parent) as temp:
        stage = Path(temp) / 'candidates'
        stage.mkdir()
        receipt = {'schema': 1, 'status': 'local-candidates', 'published': False,
                   'installedReleaseReplaced': False, 'packages': {}, 'archives': {},
                   'passingCases': progress['passingCases'], 'assemblerSha256': file_hash(Path(__file__))}
        index = {}
        for platform in PLATFORMS:
            archive = stage / f'extlibs-{platform}.zip'
            hashes = index[platform] = {}
            examples = {}
            runtime_libraries = {}
            with zipfile.ZipFile(archive, 'x', compression=zipfile.ZIP_DEFLATED) as bundle:
                for name, entry in sorted(progress['packages'].items()):
                    report_path = ROOT / entry['report']
                    report = json.loads(report_path.read_bytes())
                    path = (inputs.parent / roots[platform][name]).resolve(strict=True)
                    with package_source(path, name) as (members, read):
                        checked = verified_hashes(name, platform, entry, report, members, read)
                        examples[name] = examples_for(name, platform, report, members, checked, read)
                        if 'README.md' not in members:
                            raise ValueError(f'Missing usage guide for {name}')
                        for member in sorted(members):
                            data = read(member)
                            sha = digest(data)
                            if member in checked and checked[member] != sha:
                                raise ValueError(f'Candidate drift in {platform}/{name}/{member}')
                            relative = f'extlibs/{name}/{member}'
                            target = stage / platform / relative
                            target.parent.mkdir(exist_ok=True, parents=True)
                            with target.open('xb') as stream:
                                stream.write(data)
                            if member.startswith('native/'):
                                filename = PurePosixPath(member).name.casefold()
                                if runtime_libraries.setdefault(filename, sha) != sha:
                                    raise ValueError(f'Conflicting library {filename} under {platform}')
                            archive_file(bundle, relative, data)
                            hashes[relative] = sha
                        record = receipt['packages'].setdefault(name, {
                            'version': entry['version'], 'report': entry['report'],
                            'reportSha256': file_hash(report_path)})
                        if record['reportSha256'] != file_hash(report_path):
                            raise ValueError(f'Acceptance report changed during assembly for {name}')
                        record[platform] = {'manifestSha256': checked['xlang.package.json'],
                                            'files': len(members), 'checkedAgainstReport': len(checked),
                                            'exampleCount': len(examples[name]),
                                            'startupOnly': sum(e['suite'] == 'storage-startup-only'
                                                               for e in examples[name].values()),
                                            'simulatorOnly': sum(e['suite'] == 'simulated-usb'
                                                                 for e in examples[name].values())}
                guide = stage / platform / 'EXAMPLES.md'
                example_index(guide, platform, examples)
                hashes[guide.name] = file_hash(guide)
                archive_file(bundle, guide.name, guide.read_bytes())
            receipt['archives'][platform] = {'file': archive.name, 'bytes': archive.stat().st_size,
                                               'sha256': file_hash(archive), 'files': len(hashes)}
        save(stage / 'files.json', index)
        receipt['fileIndexSha256'] = file_hash(stage / 'files.json')
        save(stage / 'receipt.json', receipt)
        verify_bundle(stage)
        stage.rename(destination)
    return receipt


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--inputs', type=Path, help='Map each platform and package to a folder or local tar')
    parser.add_argument('--verify', action='store_true', help='Recheck an assembled directory and both archives')
    parser.add_argument('directory', type=Path)
    args = parser.parse_args()
    if bool(args.inputs) == args.verify:
        parser.error('Provide either --inputs or --verify')
    directory = args.directory.resolve()
    receipt = verify_bundle(directory) if args.verify else assemble(args.inputs.resolve(strict=True), directory)
    print(json.dumps(receipt['archives'], indent=2))


if __name__ == '__main__':
    main()
