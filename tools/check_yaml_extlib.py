"""Qualify a staged YAML package with C, xlang JIT and source-free AOT consumers."""

import argparse
from concurrent.futures import ThreadPoolExecutor
import hashlib
import json
import os
from pathlib import Path
import platform
import re
import shutil
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parents[1]


def sha256(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def run(command, cwd, env, expected=None, *, timeout=60, stdin=None):
    process = subprocess.run([str(arg) for arg in command], cwd=cwd, env=env,
                             encoding='utf-8', errors='replace', input=stdin, capture_output=True,
                             timeout=timeout)
    if process.returncode or (expected is not None and process.stdout.strip() != expected):
        raise RuntimeError(f'{command} exited {process.returncode}\n{process.stdout}{process.stderr}')
    return process.stdout.strip()


def check_constants(package, headers, work, compiler, env):
    prefixes = {'EVENT_': 'FYET_', 'TOKEN_': 'FYTT_', 'STYLE_': 'FYNS_', 'SCALAR_STYLE_': 'FYSS_',
                'COLLECTION_STYLE_': 'FYCS_', 'PARSE_': 'FYPCF_', 'WRITE_': 'fyewt_',
                'EMIT_': 'FYECF_', 'EXTRA_': 'FYEXCF_', 'WALK_': 'FYNWF_', 'COMMENT_': 'fycp_',
                'PATH_PARSE_': 'FYPPCF_', 'PATH_EXEC_': 'FYPXCF_', 'DIAG_': 'FYET_', 'REPLAY_': 'FYDICF_WANT_',
                'FYEP_': 'FYEP_', 'FYET_': 'FYET_', 'FYEM_': 'FYEM_', 'MODE_': 'fypm_'}
    checks = []
    for unit in ('options', 'stream', 'tree', 'path', 'walk', 'diagnostics'):
        source = (package / f'src/{unit}.xl').read_text(encoding='utf-8')
        for line in source.splitlines():
            if not line.startswith('export const '):
                continue
            match = re.fullmatch(r'export const (?:c_u?int|int) (\w+) = (-?\d+|0x[\da-f]+)', line)
            if not match:
                raise ValueError(f'Unverified constant declaration {line}')
            name, value = match.groups()
            key = next((prefix for prefix in prefixes if name.startswith(prefix)), None)
            if not key:
                raise ValueError(f'No SDK prefix for YAML constant {name}')
            suffix = name.removeprefix(key)
            symbol = prefixes[key] + (suffix.lower() if key in ('WRITE_', 'COMMENT_', 'MODE_') else suffix)
            if key == 'REPLAY_':
                symbol += {'BODY': '_EVENTS', 'DOCUMENT': '_BODY_EVENTS',
                           'STREAM': '_DOCUMENT_BODY_EVENTS'}[suffix]
            if name == 'PARSE_COMMENTS':
                symbol = 'FYPCF_PARSE_COMMENTS'
            checks.append(f'_Static_assert({symbol} == ({value}), "{name}");')
    expected = 214 if 'func _parserMode(' in (package / 'src/stream.xl').read_text(encoding='utf-8') else 208
    if 'func reportEvent(' in (package / 'src/stream.xl').read_text(encoding='utf-8'):
        expected = 253
    if 'EXTRA_COLOR_AUTO' in (package / 'src/options.xl').read_text(encoding='utf-8'):
        expected += 3
    if len(checks) != expected:
        raise ValueError(f'Expected {expected} stream, path, tree and diagnostic constants, found {len(checks)}')
    probe = work / 'yaml_constants.c'
    probe.write_text('#include <libfyaml.h>\n' + '\n'.join(checks) + '\n', encoding='ascii')
    run([*compiler, '-isystem', headers, '-fsyntax-only', probe], work, env)
    return len(checks)


def check_allocator_calls(allocators, alignment, atomics, arena_source):
    allocator_names = set(re.findall(r'^(fy_\w+)\(', allocators, re.M))
    alignment_names = set(re.findall(r'^static inline [^(]+?\b(fy_\w+)\(', alignment, re.M))
    arena_calls = set(re.findall(r'\b(fy_\w+)\(', arena_source))
    if len(alignment_names) != 6 or alignment_names - arena_calls:
        raise ValueError(f'Alignment API mismatch: {sorted(alignment_names - arena_calls)}')
    private_calls = {'fy_allocator_create_internal', 'fy_allocator_get_info'}
    if not private_calls <= arena_calls:
        raise ValueError('Missing pinned allocator route')

    # The Windows mapped trim path reads two FY_ATOMIC fields. This SDK
    # macro belongs to libfyaml-atomics.h, not the allocator function list.
    macros = arena_calls & {'fy_atomic_load'}
    if macros and not re.search(r'^\s*#\s*define\s+fy_atomic_load\(', atomics, re.M):
        raise ValueError('Missing fy_atomic_load macro in the pinned atomics header')
    allocator_calls = arena_calls - alignment_names - private_calls - macros
    if len(allocator_names) != 23 or allocator_names != allocator_calls:
        raise ValueError(f'Allocator API mismatch: {sorted(allocator_names ^ allocator_calls)}')
    return {'alignment_header_calls': sorted(alignment_names),
            'allocator_header_calls': sorted(allocator_calls),
            'allocator_atomic_macros': sorted(macros)}


def check_bindings(package, manifest, binary, source_root, windows, work, env):
    sources = '\n'.join((package / unit).read_text(encoding='utf-8')
                        for unit in manifest['artifact']['xlSources'])
    adapters = (package / 'include/yaml_tree_abi.h').read_text(encoding='utf-8')
    listing = run(['objdump', '-p', binary] if windows else ['nm', '-D', '--defined-only', binary], work, env)
    exports = set(re.findall(r'\b((?:xl_yaml|fy)_\w+)\s*$', listing, re.M))
    direct = set(re.findall(r'extern "(fy_\w+)"', sources))
    # Fixed-buffer adapters reject invalid spans before the direct SDK call.
    inline = dict(re.findall(r'\b(xly_\w+)\([^;{}]*\)\s*\{\s*'
                             r'(?:if \([^;{}]*\) return -1;\s*)?return (fy_\w+)\(', adapters))
    # Callback arguments borrow either two nodes or two pairs. Check the
    # identity casts separately so they never count as upstream calls.
    casts = dict(re.findall(r'static inline struct (fy_node(?:_pair)?) \*(xly_compare_\w+)'
                            r'\(void \*\w+\) \{ return \w+; \}', adapters))
    if 'xl_yaml_compare_tree' in sources:
        if casts != {'fy_node': 'xly_compare_node', 'fy_node_pair': 'xly_compare_pair'}:
            raise ValueError('YAML comparison callback types do not match')
    expected = set(re.findall(r'extern "(xly_\w+)"', sources))
    unmatched = (set(inline) | set(casts.values())) ^ expected
    if unmatched:
        raise ValueError(f'Inline YAML adapter mismatch: {sorted(unmatched)}')
    bridge = set(re.findall(r'extern "(xl_yaml_\w+)"', sources))
    missing = (direct | set(inline.values()) | bridge) - exports
    if missing:
        raise ValueError(f'Missing YAML exports: {sorted(missing)}')
    header = (package / 'include/libfyaml/libfyaml-path-exec.h').read_text(encoding='utf-8')
    declared = set(re.findall(r'^(fy_path_\w+)\([^;]*?\)\s*FY_EXPORT;', header, re.M))
    native = '\n'.join((source_root / f'native/{unit}.c').read_text(encoding='utf-8')
                       for unit in ('yaml_binding', 'yaml_path', 'yaml_stream', 'yaml_preview'))
    called = set(re.findall(r'\b(fy_path_\w+)\(', native))
    if len(declared) != 13 or declared != called:
        raise ValueError(f'YPath function inventory mismatch: {sorted(declared ^ called)}')
    dociter = (package / 'include/libfyaml/libfyaml-dociter.h').read_text(encoding='utf-8')
    iterator_names = set(re.findall(r'^(fy_\w+)\([^;]*?\)\s*FY_EXPORT;', dociter, re.M))
    iterator_calls = direct | set(inline.values()) | set(re.findall(r'\b(fy_\w+)\(', native))
    if len(iterator_names) != 16 or iterator_names - iterator_calls:
        raise ValueError(f'Document iterator API mismatch: {sorted(iterator_names - iterator_calls)}')
    composer = (package / 'include/libfyaml/libfyaml-composer.h').read_text(encoding='utf-8')
    composer = re.sub(r'/\*.*?\*/|//[^\n]*|^\s*#define[^\n]*', '', composer, flags=re.S | re.M)
    path_names = set(re.findall(r'\b(fy_(?:composer_\w+|path_\w+|parse_compose))\(', composer))
    path_calls = set(re.findall(r'\b(fy_\w+)\(', (source_root / 'native/yaml_compose.inc').read_text(encoding='utf-8')))
    if len(path_names) != 41 or path_names - path_calls:
        raise ValueError(f'Composer API mismatch: {sorted(path_names - path_calls)}')
    sizes = (package / 'include/libfyaml/libfyaml-vlsize.h').read_text(encoding='utf-8')
    size_names = set(re.findall(r'^(fy_\w+)\(', sizes, re.M))
    size_source = (source_root / 'native/yaml_size.inc').read_text(encoding='utf-8')
    size_calls = set(re.findall(r'\b(fy_\w+)\(', size_source))
    if len(size_names) != 18 or size_names != size_calls:
        raise ValueError(f'Variable-length size API mismatch: {sorted(size_names ^ size_calls)}')
    builders = (package / 'include/libfyaml/libfyaml-docbuild.h').read_text(encoding='utf-8')
    builder_names = set(re.findall(r'^(fy_\w+)\(', builders, re.M))
    builder_calls = set(re.findall(r'\b(fy_(?:document_builder_\w+|parse_load_document_with_builder))\(', native))
    if len(builder_names) != 15 or builder_names != builder_calls:
        raise ValueError(f'Document builder API mismatch: {sorted(builder_names ^ builder_calls)}')
    include = package / 'include/libfyaml'
    allocator_inventory = check_allocator_calls(
        (include / 'libfyaml-allocator.h').read_text(encoding='utf-8'),
        (include / 'libfyaml-align.h').read_text(encoding='utf-8'),
        (include / 'libfyaml-atomics.h').read_text(encoding='utf-8'),
        (source_root / 'native/yaml_arena.inc').read_text(encoding='utf-8'))
    digest = (package / 'include/libfyaml/libfyaml-blake3.h').read_text(encoding='utf-8')
    digest_names = set(re.findall(r'^(fy_blake3_\w+)\(', digest, re.M))
    digest_source = (source_root / 'native/yaml_blake3.inc').read_text(encoding='utf-8')
    digest_calls = set(re.findall(r'\b(fy_blake3_\w+)\(', digest_source))
    # File hashing uses the incremental calls with checked binary I/O.
    if len(digest_names) != 8 or digest_names ^ digest_calls != {'fy_blake3_hash_file'}:
        raise ValueError(f'Digest API mismatch: {sorted(digest_names ^ digest_calls)}')
    return {'builder_header_calls': sorted(builder_calls),
            'digest_header_calls': sorted(digest_calls),
            **allocator_inventory,
            'size_header_calls': sorted(size_names), 'composer_header_calls': sorted(path_names), 'dociter_header_calls': sorted(iterator_names), 'case': 'bindings', 'direct': sorted(direct), 'inline': inline,
            'bridge_imports': len(bridge), 'callback_casts': casts, 'path_header_calls': sorted(declared)}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--cli', type=Path, required=True)
    parser.add_argument('--package-root', type=Path, required=True)
    parser.add_argument('--native-work', type=Path, help='Run bridge allocation faults against this upstream build')
    parser.add_argument('--receipt', type=Path)
    parser.add_argument('--jobs', type=int, default=1, help='Number of independent xlang cases to run concurrently')
    parser.add_argument('--timeout', type=int, default=60, help='Seconds per xlang check, JIT, build or standalone run')
    args = parser.parse_args()
    if args.timeout < 1:
        parser.error('--timeout must be positive')
    if args.jobs < 1:
        parser.error('--jobs must be positive')
    cli = args.cli.resolve(strict=True)
    package_root = args.package_root.resolve(strict=True)
    package = package_root / 'yaml'
    manifest_path = package / 'xlang.package.json'
    manifest = json.loads(manifest_path.read_text(encoding='utf-8'))
    binary = package / manifest['loadlibs'][0]
    digest = sha256(binary)
    if manifest['native']['sha256'] != digest:
        raise ValueError('YAML native artifact does not match its manifest')
    windows = platform.system() == 'Windows'
    executable_suffix = '.exe' if windows else ''
    runtime_names = ('xl.dll', 'xlc.dll') if windows else ('libxl.so', 'libxlc.so')
    source_root = ROOT / 'lib/bindings/yaml'
    expected = {'test/boundaries.xl': 'YAML boundaries ok', 'test/stream.xl': 'YAML stream ok',
                'test/edit.xl': 'YAML editing ok', 'test/metadata.xl': 'YAML metadata ok',
                'test/io_lifetime.xl': 'YAML I/O lifetime ok', 'test/io_failures.xl': 'YAML I/O failures ok',
                'test/tree.xl': 'YAML tree ok', 'test/pointers.xl': 'YAML pointers ok',
                'test/ypath.xl': 'YAML YPath ok', 'test/tree_lifetime.xl': 'YAML tree lifetime ok',
                'test/copy_merge.xl': 'YAML copy and merge ok', 'test/sort.xl': 'YAML sorting ok',
                'test/cursor.xl': 'YAML token cursors ok', 'test/reset.xl': 'YAML parser reuse ok',
                'test/documents.xl': 'YAML multi-document reader ok', 'test/walk.xl': 'YAML node traversal ok',
                'test/replay.xl': 'YAML event replay ok', 'test/builder.xl': 'YAML document builder ok',
                'test/file_output.xl': 'YAML file round trip ok',
                'test/file_output_errors.xl': 'YAML file output guards ok',
                'test/display_styles.xl': (
                    'dock: west\ndock: west\n'
                    '\x1b[1;36mdock\x1b[0m\x1b[35m:\x1b[0m \x1b[1;37mwest\x1b[0m\n'
                    '\x1b[1;36mdock\x1b[0m\x1b[35m:\x1b[0m\x1b[32m·\x1b[0m'
                    '\x1b[1;37mwest\x1b[0m\x1b[32m↓\n\x1b[0m'),
                'test/display_errors.xl': '{"load": 8}\nYAML display bounds and retry ok',
                'test/descriptor_input.xl': 'YAML pipe reset and retained documents ok',
                'test/descriptor_errors.xl': '{"item": "valid"}\nYAML descriptor rejection ok',
                'test/file_modes.xl': 'YAML filename JSON modes and reset ok',
                'test/file_json_errors.xl': 'YAML JSON rejection and recovery ok',
                'test/file_input.xl': 'YAML file lifetime and reset ok',
                'test/file_errors.xl': 'YAML file diagnostics and recovery ok',
                'test/parser_log.xl': 'YAML parser diagnostic sharing ok',
                'test/emitter_log.xl': 'YAML emitter diagnostic sharing ok',
                'test/preview.xl': 'YAML builder preview ok',
                'test/preview_limits.xl': 'YAML builder modes ok',
                'test/builder_reset.xl': 'YAML builder recovery ok',
                'test/diagnostics.xl': 'YAML diagnostic snapshots ok', 'test/report.xl': 'YAML diagnostic output ok',
                'test/write_value_comments.xl': 'YAML mapping value comments and stream output ok',
                'test/write_value_errors.xl': 'YAML mapping value comment rejection and retry ok',
                'test/write_value_styles.xl': 'YAML mapping value styles and aliases ok',
                'test/write_sequence_comments.xl': 'YAML block sequence comment output ok',
                'test/write_sequence_errors.xl': 'YAML sequence comment rejection and retry ok',
                'test/write_sequence_levels.xl': 'YAML sequence comments across nesting and aliases ok',
                'test/pointer_location.xl': 'YAML pointer member and position snapshots ok',
                'test/pointer_offset.xl': 'YAML relative pointer neighbor lookup ok',
                'test/pointer_invalid.xl': 'YAML relative pointer syntax and array bounds ok',
                'test/alias_trailing.xl': 'YAML alias comments in tokens events and copied nodes ok',
                'test/alias_trailing_edges.xl': 'YAML flow commas block entries and alias keys ok',
                'test/alias_comments.xl': 'YAML independent alias comments ok',
                'test/edit_comments.xl': 'YAML independent token comments ok',
                'test/edit_comment_errors.xl': 'YAML comment validation and mutation guards ok',
                'test/write_comments.xl': 'YAML annotated template ok',
                'test/values.xl': 'YAML owned values ok',
                'test/node_metadata.xl': 'YAML metadata snapshots ok',
                'test/fixed_index.xl': 'YAML fixed dedup index and storage accounting ok',
                'test/fixed_index_limits.xl': 'YAML fixed index bounds and recovery ok',
                'test/byte_set.xl': 'YAML byte set ok',
                'test/byte_set_limits.xl': 'YAML byte set limits ok',
                'test/aligned_arena.xl': 'YAML aligned storage and deterministic offsets ok',
                'test/aligned_limits.xl': 'YAML aligned size and capacity guards ok',
                'test/arena.xl': 'YAML linear storage ok',
                'test/arena_limits.xl': 'YAML arena boundaries ok',
                'test/size_codec.xl': 'YAML size codec ok',
                'test/size_errors.xl': 'YAML size boundaries ok',
                'test/emit_buffer.xl': 'YAML document and node buffers ok',
                'test/bounded_stream.xl': 'YAML bounded stream ok',
                'test/diagnostic_log.xl': 'YAML diagnostic log ok',
                'test/log_boundaries.xl': 'YAML log boundaries ok',
                'test/prefix.xl': 'YAML embedded prefix byte offsets ok',
                'test/prefix_errors.xl': 'YAML embedded parse failures preserve suffix ok',
                'test/mixed_pool.xl': 'YAML mixed parsing in input order ok',
                'test/mixed_pool_errors.xl': 'YAML mixed pool validation and reservations ok',
                'test/pool.xl': 'YAML parallel results in order ok',
                'test/allocation_groups.xl': 'YAML independent tag lifetimes and reuse ok',
                'test/allocator_reset.xl': 'YAML group reset, reuse and trim ok',
                'test/allocator_reset_lifetime.xl': 'YAML reset handles outlive pool safely',
                'test/group_resize.xl': 'YAML live allocation limits and delayed release ok',
                'test/allocator_usage.xl': 'YAML live payload and storage across allocation groups ok',
                'test/allocator_usage_errors.xl': 'YAML usage of retained closed groups and recycled tags ok',
                'test/mapped_groups.xl': 'YAML mapped tail pages and stable live blocks ok',
                'test/mapped_groups_errors.xl': 'YAML mapped limits reset and closed groups ok',
                'test/group_arenas.xl': 'YAML segmented batches and independent storage ok',
                'test/group_arenas_errors.xl': 'YAML segmented limits and invalid handles ok',
                'test/group_limits.xl': 'YAML allocation group limits and closed handles ok',
                'test/byte_blocks.xl': 'YAML independent blocks and release order ok',
                'test/block_bounds.xl': 'YAML independent block ranges and stale handles ok',
                'test/pool_progress.xl': 'YAML finished counts and active reservations ok',
                'test/pool_poll.xl': 'YAML polling bounds and result lifetime ok',
                'test/pool_jobs.xl': 'YAML reserved workers and close ordering ok',
                'test/blake3.xl': 'YAML BLAKE3 modes and streams ok',
                'test/blake3_files.xl': 'YAML BLAKE3 files and lifetime ok',
                'test/anchor_references.xl': 'YAML anchor identity and direct aliases ok',
                'test/anchor_reference_errors.xl': 'YAML anchor document guards ok',
                'test/node_diagnostic.xl': 'YAML structured validation locations ok',
                'test/node_diagnostic_errors.xl': 'YAML validation argument guards ok',
                'test/writer_body.xl': 'YAML embedded tree events ok',
                'test/writer_body_errors.xl': 'YAML embedded tree output guards ok',
                'test/tree_writer.xl': 'YAML tree stream document boundaries ok',
                'test/tree_writer_errors.xl': 'YAML tree stream output guards ok',
                'test/tree_directives.xl': 'YAML editable tree directive isolation ok',
                'test/tree_directive_errors.xl': 'YAML editable tree invalid directives ok',
                'test/accept_key.xl': 'YAML accepted event pairs ok',
                'test/scan_suffix.xl': 'YAML exact fields and suppressed suffixes ok',
                'test/scan_suffix_errors.xl': 'YAML exact field errors and zero bytes ok',
                'test/scan_prefix.xl': 'YAML skipped scan prefixes and literals ok',
                'test/scan_prefix_errors.xl': 'YAML skipped scan bounds and errors ok',
                'test/scan_values.xl': 'YAML path scan and prefix matching ok',
                'test/scan_limits.xl': 'YAML scan width and range checks ok',
                'test/located_log.xl': 'YAML event and token locations ok',
                'test/located_log_errors.xl': 'YAML attached parser log and recovery ok',
                'test/fragment.xl': 'YAML raw node fragments ok',
                'test/fragment_errors.xl': 'YAML fragment write guards ok',
                'test/family.xl': 'YAML document family lifetime ok',
                'test/family_errors.xl': 'YAML document ownership guards ok',
                'test/write_indexed.xl': 'YAML indexed scalar fields and dynamic widths ok',
                'test/write_indexed_errors.xl': 'YAML indexed scalar rejection and writer recovery ok',
                'test/write_formats.xl': 'YAML formatted scalars and UTF-8 precision ok',
                'test/write_format_errors.xl': 'YAML scalar format refusal and retry ok',
                'test/write_real.xl': 'YAML real scalar precision and special values ok',
                'test/write_real_errors.xl': 'YAML real scalar guards and retry ok',
                'test/write_numbers.xl': 'YAML exact numeric scalars ok',
                'test/write_number_errors.xl': 'YAML numeric output guards ok',
                'test/accept_key_errors.xl': 'YAML pending key ownership and errors ok',
                'test/tree_builder.xl': 'YAML tree builder round trip and ownership ok',
                'test/tree_builder_errors.xl': 'YAML tree builder rejection and disposal ok',
                'test/tag_bindings.xl': 'YAML tag bindings ok',
                'test/event_details.xl': 'YAML event details ok',
                'test/tag_spans.xl': 'YAML tag spans and directives ok',
                'test/document_bounds.xl': 'YAML node boundaries and scalar styles ok',
                'test/lookup_values.xl': 'YAML direct lookups ok',
                'test/lookup_lifetime.xl': 'YAML lookup ownership ok',
                'test/compare_values.xl': 'YAML custom comparison ok',
                'test/compare_guards.xl': 'YAML comparison guards ok',
                'test/remove_pair.xl': 'YAML positional mapping removal ok',
                'test/remove_pair_errors.xl': 'YAML positional removal errors ok',
                'test/rename_keys.xl': 'YAML renamed keys ok',
                'test/rename_errors.xl': 'YAML key rollback ok',
                'test/metadata_lifetime.xl': 'YAML metadata lifetime ok',
                'test/references.xl': 'YAML reference values ok',
                'test/reference_errors.xl': 'YAML reference checks ok',
                'test/replace_values.xl': 'YAML replacement parent links ok',
                'test/replace_errors.xl': 'YAML replacement rollback ok',
                'test/value_errors.xl': 'YAML value errors ok',
                'test/write_comment_errors.xl': 'YAML comment errors ok',
                'test/token_classes.xl': 'YAML token classes ok',
                'test/stream_report.xl': 'YAML streaming diagnostic ownership ok',
                'test/lookahead.xl': 'YAML lookahead and rollback ok',
                'test/lookahead_errors.xl': 'YAML lookahead guards ok',
                'test/subtree.xl': 'YAML selective subtree ok', 'test/subtree_errors.xl': 'YAML subtree recovery ok',
                'test/compose_resolved_batch.xl': 'YAML resolved batches match document replay',
                'test/compose_batch.xl': 'YAML composition resumes across path batches ok',
                'test/compose_batch_errors.xl': 'YAML composition pause lifetime and rollback ok',
                'test/compose_skip.xl': 'YAML path skip and resume ok',
                'test/compose_skip_errors.xl': 'YAML path skip guards ok',
                'test/compose.xl': 'YAML path snapshots ok', 'test/compose_alias.xl': 'YAML path alias resolution ok',
                'test/compose_lifetime.xl': 'YAML path callback lifetime ok'}
    if sorted(manifest['coverage']['tests']) != sorted(expected):
        raise ValueError('Incomplete or unexpected YAML test manifest')
    cases = [('examples/document.xl', 'YAML document ok'), ('examples/callbacks.xl', 'YAML callbacks ok'),
             ('examples/query.xl', 'YAML query ok'), ('examples/overlay.xl', 'localhost:8080 [http, metrics]'),
             ('examples/sort.xl', 'primary,backup,archive'), ('examples/lengths.xl', '6 scalars, longest 9 bytes'),
             ('examples/manifests.xl', 'api app:2\napi metrics:1\nworker jobs:3\n2 services, 3 images'),
             ('examples/validate_stock.xl', 'YAML stock validation ok'),
             ('examples/lint_port.xl', 'service.yml:2:7: error: Expected port 1 to 65535\nport: 70000\n      ^~~~~'),
             ('examples/first_scan.xl', 'Accepted A17 12 and B21 7, skipped 1'),
             ('examples/packing_rules.xl', 'carton:\n  limit:\n    # 每件要单独包裹\n    # 不可叠放第二层\n    6 # 件\n  liner:\n    # 易碎品用泡棉内衬\n    foam\nstation: P3\n\npack 14 units in 3 cartons with foam'),
             ('examples/picking_steps.xl', 'bins:\n- A-03 # 先取纸箱\n# 冷藏区\n- C-07 # 装入保温袋\n- D-12 # 易碎品放在最上层\nstation: P2\n\npicking route P2 last bin D-12'),
             ('examples/shift_gap.xl', 'sorting shift 3 gap 15 minutes'),
             ('examples/route_exceptions.xl', 'hospital 08:30 call desk'),
             ('examples/route_notes.xl', 'North 15 min, South 5 min'),
             ('examples/printer_labels.xl', 'N12-00042 00042/N12'),
             ('examples/shelf_tags.xl', 'N12-007 00000421 82.5%'),
             ('examples/load_templates.xl', '3 cartons 29 units'),
             ('examples/manifest_slices.xl', 'Active cartons 12'),
             ('examples/sort_lots.xl', 'Lane A lot 2048\nLane A lot 2050\nManual review 1'),
             ('examples/dock_manifest.xl', 'Dock 3 unload 72 boxes'),
             ('examples/route_limits.xl', 'Line 2 column 13 capacity must be positive'),
             ('examples/packing_note.xl', 'A17 2 packages 9 units'),
             ('examples/shift_routes.xl', 'Morning trips 9 west next shift 4'),
             ('examples/stock_export.xl', 'Bin 007 adjustment -3, recount pending'),
             ('examples/keep_latest.xl', 'Kept B21 B02, A17 B03'),
             ('examples/config_changes.xl', 'north 2\nwest 3'),
             ('examples/anchor_impact.xl', 'Retry policy affects /build, /test'),
             ('examples/check_quantity.xl', '2,11 Quantity must be positive'),
             ('examples/shipment_manifest.xl', 'B17 East West 10'),
             ('examples/dispatch_record.xl', '东区 6 LOAD 09:30'),
             ('examples/intake_formats.xl', '30 units, review terminal.json'),
             ('examples/inspect_manifests.xl', '19 pieces, review west'),
             ('examples/split_load.xl', '2 shipments East West'),
             ('examples/dispatch_tags.xl', 'A-17 to East'),
             ('examples/pick_list.xl', 'East 3 lines'),
             ('examples/route_schema.xl', 'Stock R-02\nReturn T-17'),
             ('examples/dispatch_plan.xl', 'Dispatch D-17 via west'),
             ('examples/label_batches.xl', 'Printed B03, active batches 2'),
             ('examples/cold_chain.xl', 'N12 peak 5.13 C, hold for review'),
             ('examples/dispatch_route.xl', 'Dispatch N12 via gate 6'),
             ('examples/batch_budget.xl', '2 labels retained, 6 live bytes, staging released'),
             ('examples/seal_routes.xl', '3 labels sealed, sample B02'),
             ('examples/sort_parcels.xl', '3 parcels dispatched, 1 held for pickup'),
             ('examples/pallet_weights.xl', '2 pallets, 100 kg, 3 to review'),
             ('examples/arrival_index.xl', 'Two trucks, 4 labels, 1 repeat'),
             ('examples/batch_reset.xl', '2 drafts discarded, B03 and A18 ready'),
             ('examples/shift_capacity.xl', 'B03 acknowledged, back to 1 lane'),
             ('examples/reprint_queue.xl', '1 pending label for B03'),
             ('examples/manifest_progress.xl', '4 checked, 1 rejected, 24 units'),
             ('examples/review_picks.xl', 'B03: 2'),
             ('examples/manifest_pipe.xl', '{"dock": "A17", "units": 24}\n{"dock": "B03", "units": 8}'),
             ('examples/incoming_files.xl', '24 accepted, review return.json'),
             ('examples/route_files.xl', 'north 2\nwest 3\nRoutes 2 stops 5'),
             ('examples/inspect_shipments.xl', 'Rejected shipment forms 1'),
             ('examples/route_preview.xl', 'east ships milk and bread'),
             ('examples/scan_batch.xl', '3 scans accepted, 2 repeats'),
             ('examples/slot_manifest.xl', 'Dock A offset 64 Dock B offset 128'),
             ('examples/pick_batch.xl', '2 pick tickets packed'),
             ('examples/record_log.xl', 'Order 71 sent to 苏州'),
             ('examples/ticket_buffer.xl', 'Ticket fits in 64 bytes'),
             ('examples/deploy_check.xl', '<  3:10>: [ERR]: Disable debug for production'),
             ('examples/manifest_audit.xl', '!ci!steps lines 3 through 7'),
             ('examples/dispatch_zone.xl', 'East cold orders use dock 3'),
             ('examples/check_headers.xl', 'Connection changed to close'),
             ('examples/migrate_config.xl', '/http/listenPort 8080'),
             ('examples/route_owners.xl', '/routes/0 platform\n/routes/2 billing'),
             ('examples/share_retry.xl', 'api 3 attempts\nworker 3 attempts'),
             ('examples/deploy_override.xl', '/deploy/targets/1 east\nReady 2026.12 # stable'),
             ('examples/job_manifest.xl', '"name": "nightly: west"\n"args":\n- "--label"\n- "[blue, green]"\n"env":\n  "DRY_RUN": "false"\n  "BATCH": "0042"'),
             ('examples/pickup_cutoff.xl', '# Last pickup for north route\ncutoff: "17:30" # arrive 15 min early\nroute: north'),
             ('examples/worker_config.xl', '# 并发任务数\nworkers: 3 # 1 to 8\n# 失败后重试\nretry:\n  delay: 5 # seconds'),
             ('examples/workers.xl', '3 workers for 6 jobs'),
             ('examples/region.xl', 'west api\nwest cache\nwest mail'),
             ('examples/replicas.xl', 'Document 1 /services/1/replicas has 1\nDocument 2 /services/0/replicas has 0\n2 services below the minimum'),
             ('examples/select_manifest.xl', 'api app:2\nworker jobs:3')]
    cases.extend((case, expected[case]) for case in manifest['coverage']['tests'])
    route_file = package / 'examples/route_files.yaml'
    runtime = [cli, *(cli.with_name(name) for name in runtime_names)]
    inputs = [*runtime, route_file, manifest_path, binary,
              *(package / source for source in manifest['artifact']['xlSources']),
              *sorted(path for path in (package / 'include').glob('**/*') if path.is_file()),
              *(package / case for case, _ in cases), source_root / 'test/native.c']
    if args.native_work:
        upstream = args.native_work.resolve(strict=True)
        archive = upstream / f"libfyaml-{manifest['native']['platform']}/libfyaml_static.a"
        headers = upstream / f"libfyaml-{manifest['native']['version']}/include"
        inputs += [archive, source_root / 'native/yaml_binding.c', source_root / 'native/yaml_stream.c',
                   source_root / 'native/yaml_binding.h', source_root / 'native/yaml_cursor.inc',
                   source_root / 'native/yaml_preview.c',
                   source_root / 'native/yaml_blake3.inc',
                   source_root / 'native/yaml_arena.inc', source_root / 'native/yaml_tree_builder.inc',
                   source_root / 'native/yaml_tree_writer.inc', source_root / 'native/yaml_pool.inc',
                   source_root / 'native/yaml_size.inc', source_root / 'native/yaml_scan.inc',
                   source_root / 'native/yaml_format.inc',
                   source_root / 'native/yaml_compose.inc', source_root / 'include/yaml_compose_abi.h',
                   source_root / 'include/yaml_stream_abi.h',
                   source_root / 'test/file_failures.h',
                   source_root / 'include/yaml_io_abi.h', source_root / 'test/allocation_failures.c',
                   source_root / 'include/yaml_tree_abi.h', source_root / 'native/yaml_path.c',
                   cli.parent / 'include/__xl_runtime/xrt_decl.h']
        if 'test/alias_trailing.xl' in manifest['coverage']['tests']:
            inputs.append(source_root / 'test/alias_comment_failures.c')
            scanner = upstream / 'fy-parse-xlang.c'
            if sha256(scanner) != '47429b418b05f47850e6579be7c5c8f7ba9ef4b7c7170d23a6a39d3112c453d9':
                raise ValueError('Unexpected alias scanner in the native build')
            inputs += [headers.parent / 'src/lib/fy-parse.c', scanner, upstream / 'xlang-alias-comments.cmake']
        if 'test/write_sequence_comments.xl' in manifest['coverage']['tests']:
            emitter = upstream / 'fy-emit-xlang.c'
            expected_emitter = '228dd4364aefd88c6d8eb50e7766da4e33173bebe04442812f2d01b2903c6ef4'
            if 'test/write_value_comments.xl' in manifest['coverage']['tests']:
                expected_emitter = '23e8a68a39e56d65264b82706b2e38935e07dbe4db66e9f9e279b0c13efb9137'
            if sha256(emitter) != expected_emitter:
                raise ValueError('Unexpected streaming emitter in the native build')
            inputs += [headers.parent / 'src/lib/fy-emit.c', emitter]
        inputs.append(headers.parent / 'src/util/fy-win32.h')
        inputs += [headers.parent / 'src/lib/fy-docbuilder.h', headers.parent / 'src/lib/fy-doc.h',
                   headers.parent / 'src/thread/fy-thread.h', headers.parent / 'src/lib/fy-parse.h',
                   headers.parent / 'src/lib/fy-input.h', archive.parent / 'config.h']
        inputs += [headers.parent / 'src/allocator' / name for name in (
            'fy-allocator-mremap.c', 'fy-allocator-mremap.h',
            'fy-allocator-malloc.c', 'fy-allocator-malloc.h', 'fy-allocator.c', 'fy-allocator.h',
            'fy-allocator-dedup.c', 'fy-allocator-linear.c', 'fy-allocator-dedup.h', 'fy-allocator-linear.h')]
        for header in ('libfyaml-core.h', 'libfyaml-util.h', 'libfyaml-path-exec.h', 'libfyaml-dociter.h',
                       'libfyaml-composer.h', 'libfyaml-vlsize.h', 'libfyaml-allocator.h', 'libfyaml-align.h', 'libfyaml-docbuild.h',
                       'libfyaml-thread.h', 'libfyaml-atomics.h'):
            sdk_header = headers / 'libfyaml' / header
            if sha256(sdk_header) != sha256(package / 'include/libfyaml' / header):
                raise ValueError(f'Modified public header {header}')
            inputs.append(sdk_header)
    input_hashes = {path: sha256(path) for path in inputs}

    compiler_env = dict(os.environ, XLANG_PACKAGE_PATH=str(package_root))
    artifact_env = os.environ.copy()
    artifact_env.pop('XLANG_PACKAGE_PATH', None)
    results = []
    with tempfile.TemporaryDirectory(prefix='xlang-yaml-test-') as directory:
        work = Path(directory)
        if args.native_work:
            bindings = check_bindings(package, manifest, binary, source_root, windows, work, compiler_env)
        routes = work / '线路 #1.yaml'
        shutil.copyfile(route_file, routes)
        broken = work / 'broken.yml'
        broken.write_bytes(b'stops: [1, }\n')
        for env in (compiler_env, artifact_env):
            env['XLANG_YAML_ROUTES'] = str(routes)
            env['XLANG_YAML_BROKEN'] = str(broken)
        deployed = work / 'standalone'
        deployed.mkdir()
        shutil.copy2(binary, deployed)
        if not windows:
            artifact_env['LD_LIBRARY_PATH'] = str(deployed)

        def verify_case(case):
            relative, output = case
            source = package / relative
            executable = deployed / (source.parent.name + '_' + source.stem + executable_suffix)
            run([cli, 'check', source], cli.parent, compiler_env, timeout=args.timeout)
            target = work / (source.parent.name + '_' + source.stem + '-线路 #2.yaml')
            jit = dict(compiler_env, XLANG_YAML_OUTPUT=str(target))
            aot = dict(artifact_env, XLANG_YAML_OUTPUT=str(target.with_suffix('.aot.yaml')))
            stdin = {'test/descriptor_input.xl': 'name: 西仓\n---\nname: 东仓\n',
                     'examples/manifest_pipe.xl': 'dock: A17\nunits: 24\n---\ndock: B03\nunits: 8\n'}.get(relative)
            try:
                run([cli, 'run', source], cli.parent, jit, output, timeout=args.timeout, stdin=stdin)
                run([cli, 'build', source, '-o', executable], cli.parent, compiler_env, timeout=args.timeout)
                run([executable], deployed, aot, output, timeout=args.timeout, stdin=stdin)
                if relative in ('test/blake3_files.xl', 'test/file_output.xl', 'test/file_output_errors.xl', 'examples/dispatch_plan.xl'):
                    data = Path(jit['XLANG_YAML_OUTPUT']).read_bytes()
                    if not data or data != Path(aot['XLANG_YAML_OUTPUT']).read_bytes():
                        raise ValueError(f'Inconsistent JIT and AOT file output for {relative}')
                    if relative == 'test/file_output.xl' and data != b'{"count": 3}\n':
                        raise ValueError('Unexpected JSON output or trailing bytes after replacement')
                return {'case': relative, 'check': True, 'jit': True, 'aot': True}
            finally:
                # Keep only the shared runtime and fixtures between cases.
                # Clean a failed build or run before scheduling another case.
                for artifact in (executable, target, Path(aot['XLANG_YAML_OUTPUT'])):
                    artifact.unlink(missing_ok=True)

        with ThreadPoolExecutor(max_workers=args.jobs) as pool:
            results.extend(pool.map(verify_case, cases))

        native = deployed / ('native-test' + executable_suffix)
        link = [binary] if windows else [f'-L{binary.parent}', f'-l:{binary.name}']
        run(['gcc', '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror',
             source_root / 'test/native.c', *link, '-o', native], work, compiler_env)
        run([native], deployed, artifact_env, 'YAML C boundaries ok')
        results.append({'case': 'test/native.c', 'dynamic_c_consumer': True})
        if args.native_work:
            results.append(bindings)
            faults = work / ('allocation-failures' + executable_suffix)
            options = [] if windows else ['-D_POSIX_C_SOURCE=200809L', '-pthread']
            common = ['gcc', '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror', '-DXL_YAML_TEST_PARSE_GATE', *options,
                      '-isystem', cli.parent / 'include']
            constants = check_constants(package, headers, work, common, compiler_env)
            results.append({'case': 'yaml_constants.c', 'verified_constants': constants})
            objects = []
            private_headers = [arg for part in ('lib', 'util', 'xxhash', 'thread', 'allocator', 'blake3')
                               for arg in ('-isystem', headers.parent / 'src' / part)]
            for unit in ('yaml_binding', 'yaml_stream', 'yaml_path', 'yaml_preview'):
                bridge = work / f'{unit}-alloc.o'
                shim = ['-include', source_root / 'test/file_failures.h'] if unit == 'yaml_stream' else []
                if unit == 'yaml_preview':
                    shim = ['-Dfy_token_set_comment=xl_yaml_test_set_comment']
                run([*common, '-isystem', headers, *private_headers, '-isystem', archive.parent,
                     *shim, '-Dmalloc=xl_yaml_test_malloc',
                     '-Dcalloc=xl_yaml_test_calloc', '-c', source_root / 'native' / f'{unit}.c',
                     '-o', bridge], work, compiler_env)
                objects.append(bridge)
            run([*common, '-isystem', headers, '-DXL_YAML_TEST_FILE_FAILURES',
                 source_root / 'test/allocation_failures.c', *objects, archive, '-lm',
                 '-o', faults], work, compiler_env)
            run([faults], work, artifact_env, 'YAML binding allocation failures ok')
            results.append({'case': 'test/allocation_failures.c', 'bridge_allocation_faults': True,
                            'scalar_format_allocation_failures': 4,
                            'display_modes': 4, 'display_flush_and_close_faults': True,
                            'descriptor_comparison': True, 'descriptor_lifetime_faults': True,
                            'filename_mode_comparison': True, 'filename_mode_recovery': True,
                            'file_flush_and_close_faults': True, 'resolved_tag_prefix_faults': True,
                            'custom_tree_builder_faults': True, 'accepted_pair_faults': True,
                            'comment_token_rollback': True,
                            'tree_directive_faults': True, 'tree_stream_faults': True,
                            'fixed_index_reset_rollback': True, 'fixed_index_capacity': True,
                            'group_reset_without_allocation': True, 'group_reset_stale_handles': True,
                            'individual_block_release': True, 'block_alignments': 13,
                            'pool_readiness_gate': True, 'pool_completion_samples': True,
                            'pool_input_faults': True, 'pool_join_lifetime': True,
                            'heap_usage_backends': 3, 'heap_usage_reuse_cycles_per_backend': 32,
                            'mapped_reset_cycles': 32, 'mapped_trim_preserves_addresses': True,
                            'segmented_reset_cycles': 128, 'segmented_address_alignment': 65536,
                            'aligned_arena_offsets': True, 'aligned_arena_faults': True,
                            'composition_batches': True,
                            'path_scan_suppression': True,
                            'path_scan_comparison': True, 'path_scan_faults': True,
                            'prefix_input_faults': True, 'writer_body_faults': True,
                            'node_diagnostic_restore': True,
                            'digest_io_recovery': True})
            if 'test/alias_trailing.xl' in manifest['coverage']['tests']:
                alias_faults = work / ('alias-comment-failures' + executable_suffix)
                run([*common, '-isystem', headers, source_root / 'test/alias_comment_failures.c',
                     archive, '-Wl,--wrap=fy_token_comment_handle', '-lm', '-o', alias_faults], work, compiler_env)
                run([alias_faults], work, artifact_env, 'alias comment faults and recovery ok', timeout=30)
                results.append({'case': 'test/alias_comment_failures.c', 'right_comment_faults': 2,
                                'stream_error': True, 'fresh_parser_recovery': True})
        version = run([cli, '--version'], cli.parent, compiler_env)

    for path, before in input_hashes.items():
        if sha256(path) != before:
            raise RuntimeError(f'Input changed during validation: {path}')
    report = {'platform': manifest['native']['platform'], 'version': version,
              'package': manifest['name'], 'packageVersion': manifest['version'],
              'runtime_sha256': {path.name: input_hashes[path] for path in runtime},
              'manifest_sha256': input_hashes[manifest_path], 'backend_sha256': digest,
              'source_sha256': {path.relative_to(package).as_posix(): input_hashes[path] for path in inputs
                                if path.is_relative_to(package) and path not in (manifest_path, binary)},
              'native_test_sha256': {path.relative_to(source_root).as_posix(): input_hashes[path] for path in inputs
                                     if path.is_relative_to(source_root)},
              'results': results}
    if args.native_work:
        report['native_build_sha256'] = {path.name: input_hashes[path] for path in inputs
                                         if path.is_relative_to(upstream) or path.name == 'xrt_decl.h'}
    if args.receipt:
        args.receipt.write_text(json.dumps(report, indent=2) + '\n', encoding='utf-8')
    print(json.dumps(report, indent=2))


if __name__ == '__main__':
    main()
