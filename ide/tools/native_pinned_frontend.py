"""Recover the reviewed xlang-ls frontend using only local Git objects.

The engine commit contains the compiler and XRT. Its generated SDK is not
tracked, so replay a small, checked delta against the retained SDK headers
in the same commit. Every output must match the existing compiler profile.
"""
from __future__ import annotations

import hashlib
import io
import os
from pathlib import Path, PurePosixPath
import subprocess
import tempfile

import native_final_c_interop_profile as profile


SDK_BASE = 'dev/release-materials/sources/lsp-current-async-frontend-20261103/frontend/'
SDK_PATCH = Path(__file__).resolve().with_name('native_current_currency_sdk.patch')
SDK_PATCH_SHA256 = '06c11d520f186f5b1edc62e12aa92f4031576d059467534ab2585990093cb971'


def git(directory, args, data):
    env = dict(os.environ, GIT_NO_LAZY_FETCH='1', GIT_TERMINAL_PROMPT='0')
    # Resolve the checkout from cwd even when called from another Git hook.
    for name in ('GIT_DIR', 'GIT_WORK_TREE', 'GIT_INDEX_FILE', 'GIT_PREFIX'):
        env.pop(name, None)
    if args[0] == 'apply':
        # Keep git apply's prefix local to the private header directory.
        env['GIT_CEILING_DIRECTORIES'] = str(directory.parent)
    try:
        result = subprocess.run(['git', '--no-replace-objects', '-c', 'core.autocrlf=false', *args],
                                cwd=directory, env=env, input=data, capture_output=True, timeout=90)
    except (OSError, subprocess.TimeoutExpired) as error:
        raise ValueError(f'Cannot run git {args[0]} for the pinned frontend: {error}') from error
    if result.returncode:
        raise ValueError(f'Cannot run git {args[0]} for the pinned frontend: '
                         + result.stderr.decode('utf8', 'replace').strip()[:512])
    return result.stdout


def extract(repository, folder, delta):
    revision = profile.CURRENCY_RECORD['engineSourceRevision']
    names = {}
    for name in profile.CURRENCY_PINS:
        path = PurePosixPath(name)
        if (not path.parts or path.is_absolute() or '..' in path.parts or path.as_posix() != name
                or any(c in name for c in '\\:\n\r\0') or path.parts[0] not in ('lib', 'src', 'release')):
            raise ValueError('Invalid pinned frontend path: ' + name)
        names[name] = SDK_BASE + name if name.startswith('release/include/') else name
    requests = ''.join(f'{revision}:{name}\n' for name in names.values()).encode()
    stream = io.BytesIO(git(repository, ['cat-file', '--batch'], requests))
    for name, tracked in names.items():
        header = stream.readline().split()
        if len(header) != 3 or header[1] != b'blob' or not header[2].isdigit():
            raise ValueError(f'Missing {revision}:{tracked}. Use a checkout with the pinned engine '
                             'commit or pass --frontend-root with a verified frontend.')
        size = int(header[2])
        data = stream.read(size)
        if len(data) != size or stream.read(1) != b'\n':
            raise ValueError('Truncated Git blob for ' + name)
        if tracked != name:
            data = data.replace(b'\r\n', b'\n')
        target = folder / name
        target.parent.mkdir(exist_ok=True, parents=True)
        target.write_bytes(data)
    if stream.read(1):
        raise ValueError('Unexpected trailing Git output while restoring the frontend')
    git(folder / 'release/include', ['apply', '--no-index', '--unidiff-zero',
                                     '--whitespace=nowarn', '-p2', '-'], delta)


def prepare(repository: Path, destination: Path):
    """Produce the usual frontend-inputs tree, without retaining a second SDK."""
    try:
        delta = SDK_PATCH.read_bytes()
    except OSError as error:
        raise ValueError(f'Cannot read pinned language-server SDK patch: {error}') from error
    if hashlib.sha256(delta).hexdigest() != SDK_PATCH_SHA256:
        raise ValueError('Pinned language-server SDK patch changed')
    helper = Path(__file__).resolve()
    inputs = {str(helper): profile.sha(helper), str(SDK_PATCH): SDK_PATCH_SHA256}
    if destination.is_symlink() or destination.exists():
        raise ValueError('Pinned frontend destination already exists: ' + str(destination))
    destination = destination.resolve()
    revision = profile.CURRENCY_RECORD['engineSourceRevision']
    with tempfile.TemporaryDirectory(dir=destination.parent, prefix='lsp-git-') as temporary:
        source = Path(temporary).resolve()
        extract(repository, source, delta)
        if profile.pins_for(source) is not profile.CURRENCY_PINS:
            raise ValueError('Restored frontend does not match the pinned engine revision')
        frontend, metadata = profile.prepare(source, destination)
        # Use stable Git identities instead of retaining paths to temporary blobs.
        for name, digest in metadata['originalInputs'].items():
            if not Path(name).is_relative_to(source):
                inputs[name] = digest
        for row in metadata['transformations']:
            prefix = SDK_BASE if row['path'].startswith('release/include/') else ''
            row['source'] = 'git:' + revision + ':' + prefix + row['path']
    for name, expected in profile.CURRENCY_PINS.items():
        inputs[str(frontend / name)] = expected
    for name, expected in inputs.items():
        if profile.sha(name) != expected:
            raise ValueError('Pinned frontend input changed: ' + name)
    metadata.update(sourceRoot='git:' + revision, originalInputs=inputs,
                    engineSourceRevision=revision, sdkBase=SDK_BASE, sdkPatchSha256=SDK_PATCH_SHA256)
    return frontend, metadata
