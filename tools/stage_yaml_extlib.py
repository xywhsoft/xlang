"""Build the pinned libfyaml backend and stage a yaml package for this host."""

import argparse
import hashlib
import io
import json
from pathlib import Path
import platform
import re
import shutil
import subprocess
import tarfile
import urllib.request


ROOT = Path(__file__).resolve().parents[1]
BINDING = ROOT / 'lib/bindings/yaml'
VERSION = '0.9.6'
UPSTREAM = f'https://codeload.github.com/pantoniou/libfyaml/tar.gz/refs/tags/v{VERSION}'
SHA256 = '2d016379a69f6cf6beaf06d12bcefe1ad1784bab28fbb41a6fa8d49d25f1bc0a'


def run(*command):
    subprocess.run([str(item) for item in command], check=True)


def source_tree(work):
    archive = work / f'libfyaml-{VERSION}.tar.gz'
    if archive.is_file():
        content = archive.read_bytes()
    else:
        with urllib.request.urlopen(UPSTREAM, timeout=45) as response:
            content = response.read(2 * 1024 * 1024)
    if hashlib.sha256(content).hexdigest() != SHA256:
        raise ValueError(f'libfyaml {VERSION} archive SHA-256 mismatch')
    if not archive.is_file():
        archive.write_bytes(content)
    source = work / f'libfyaml-{VERSION}'
    with tarfile.open(fileobj=io.BytesIO(content), mode='r:gz') as tar:
        # Check a reused build tree against the pinned archive before compiling.
        if source.exists():
            for item in tar.getmembers():
                if item.isfile() and (work / item.name).read_bytes() != tar.extractfile(item).read():
                    raise ValueError(f'Modified libfyaml source: {item.name}')
        else:
            tar.extractall(work, filter='data')
    return source


def alias_parser(source, work):
    """Use libfyaml's scalar comment handling for aliases without editing the SDK."""
    parser = source / 'src/lib/fy-parse.c'
    original = parser.read_bytes()
    if hashlib.sha256(original).hexdigest() != 'cba44eb59fcadf5f5eb499fef4fe6a95bc3eb250643e54b5c6251e1d6fe63110':
        raise ValueError('Unexpected libfyaml alias scanner')
    start = original.index(b'int fy_fetch_anchor_or_alias(')
    end = original.index(b'\nint fy_fetch_tag(', start)
    body = original[start:end]
    if body.count(b'\n\treturn 0;') != 1:
        raise ValueError('Unexpected alias token return')
    # The helper may scan a following flow comma. Call it after saving the
    # simple key and setting scanner state, just as the scalar scanner does.
    body = body.replace(b'\n\treturn 0;',
                        b'\n\tif (type == FYTT_ALIAS)\n'
                        b'\t\treturn fy_parse_handle_comments_after_token(fyp, fyt);\n'
                        b'\treturn 0;')
    patched = original[:start] + body + original[end:]
    # The flow-comma handler attaches a trailing comment to the last
    # queued value. Keep the alias in that queue until it sees the comma.
    predicate = b'if (fyt->type != FYTT_SCALAR &&\n\t    fyt->type != FYTT_FLOW_SEQUENCE_END'
    if patched.count(predicate) != 1:
        raise ValueError('Unexpected flow comment predicate')
    patched = patched.replace(predicate, predicate.replace(
        b'FYTT_SCALAR &&', b'FYTT_SCALAR &&\n\t    fyt->type != FYTT_ALIAS &&'))
    # The pinned helper loops back to its own error label if allocation
    # of a comment handle fails. Return through the existing error exit.
    loop = b'\nerr_out:\n\trc = -1;\n\tgoto err_out;\n}'
    start = patched.index(b'int fy_attach_comments_if_any(')
    end = patched.index(b'int fy_fetch_flow_collection_entry(', start)
    helper = patched[start:end]
    if helper.count(loop) != 1:
        raise ValueError('Unexpected comment error exit')
    patched = patched[:start] + helper.replace(loop, b'\nerr_out:\n\treturn -1;\n}') + patched[end:]
    output = work / 'fy-parse-xlang.c'
    if not output.exists() or output.read_bytes() != patched:
        output.write_bytes(patched)
    return output


def sequence_emitter(source, work):
    """Keep streaming scalar comments at the correct block indentation."""
    original = (source / 'src/lib/fy-emit.c').read_bytes()
    if hashlib.sha256(original).hexdigest() != '1c5b28ea447786bead177d20a60595c802db56df55506764ed3e2b57e934c20e':
        raise ValueError('Unexpected libfyaml streaming emitter')
    prolog = b'\tfy_emit_sequence_item_prolog(emit, sc, fyt_item);\n'
    if original.count(prolog) != 1:
        raise ValueError('Unexpected streaming sequence prolog')
    # In 0.9.6 either a preceding right comment or the current top comment
    # can leave HANGING_INDENT set. The block prolog already emitted the
    # line break, indentation and dash. A second indent detaches the value.
    patched = original.replace(prolog, prolog +
                               b'\tif (!sc->flow && fy_emit_is_block_mode(emit) && fy_emit_output_comments(emit))\n'
                               b'\t\tsc->flags &= ~DDNF_HANGING_INDENT;\n')
    # A scalar value in a block mapping never reaches the root-only
    # comment path. Emit its top comment after the colon, before any
    # anchor or tag. Keep the parent indent for the next mapping key.
    value = b'\tfy_emit_mapping_value_prolog(emit, sc, fyt_value);\n\n\tret = fy_emit_streaming_node'
    if patched.count(value) != 1:
        raise ValueError('Unexpected streaming mapping value prolog')
    comment = (
        b'\tif (fye->type == FYET_SCALAR && !sc->flow && fy_emit_is_block_mode(emit) &&\n'
        b'\t    fy_emit_token_has_comment(emit, fyt_value, fycp_top)) {\n'
        b'\t\tint value_indent = fy_emit_increase_indent(emit, sc->flags, sc->indent);\n'
        b'\t\temit->s_indent = value_indent;\n'
        b'\t\tfy_emit_token_comment(emit, fyt_value, sc->flags, value_indent, fycp_top);\n'
        b'\t}\n'
    )
    patched = patched.replace(value, value.replace(b'\n\n', b'\n' + comment + b'\n'))
    output = work / 'fy-emit-xlang.c'
    if not output.exists() or output.read_bytes() != patched:
        output.write_bytes(patched)
    return output


def parser_overlay(source, work):
    alias_parser(source, work)
    sequence_emitter(source, work)
    overlay = work / 'xlang-alias-comments.cmake'
    # Only the static target used by the binding gets the replacement.
    overlay.write_text('''\
if(CMAKE_CURRENT_SOURCE_DIR STREQUAL CMAKE_SOURCE_DIR)
  function(xlang_alias_comments)
    get_target_property(inputs fyaml_static SOURCES)
    foreach(unit parse emit)
      list(FIND inputs "src/lib/fy-${unit}.c" at)
      if(at LESS 0)
        message(FATAL_ERROR "Unexpected libfyaml ${unit} source list")
      endif()
      list(REMOVE_AT inputs ${at})
      list(INSERT inputs ${at} "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/fy-${unit}-xlang.c")
    endforeach()
    set_property(TARGET fyaml_static PROPERTY SOURCES "${inputs}")
  endfunction()
  cmake_language(DEFER CALL xlang_alias_comments)
endif()
''', encoding='utf-8')
    return overlay


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--build-dir', type=Path, required=True)
    parser.add_argument('--package-root', type=Path, required=True)
    parser.add_argument('--jobs', type=int, default=4)
    parser.add_argument('--runtime-include', type=Path, help='xlang SDK include root for the callback owner ABI')
    parser.add_argument('--package-version', default='2.75.0')
    args = parser.parse_args()
    host = platform.system()
    if host not in ('Windows', 'Linux') or platform.machine().lower() not in ('x86_64', 'amd64'):
        parser.error('Expected Windows x64 or Linux x86_64')
    windows = host == 'Windows'
    platform_name = 'win_x64' if windows else 'linux_x64'
    sdk = (args.runtime_include or ROOT / 'release' / platform_name / 'include').resolve(strict=True)
    library = 'xlang_yaml.dll' if windows else 'libxlang_yaml.so'
    work = args.build_dir.resolve()
    destination = args.package_root.resolve() / 'yaml'
    if destination.exists():
        parser.error(f'Use a fresh package root: {destination} already exists')

    work.mkdir(parents=True, exist_ok=True)
    source = source_tree(work)
    # The mapped allocator relies on VirtualAlloc and whole-view release
    # in this Windows shim. Recheck its semantics on an SDK upgrade.
    win32 = source / 'src/util/fy-win32.h'
    if hashlib.sha256(win32.read_bytes()).hexdigest() != 'dedd7c149a486a3c2ca9e3165e4e72ab9d8b3bd8d9c6a067250d217d3438304d':
        raise ValueError('Unexpected libfyaml memory mapping shim')
    # The 0.9.6 per-object release adapter depends on the malloc entry layout
    # and the exact argument convention in fy_malloc_tag_free.
    # Fixed dedup indexes share a linear parent using the in-place constructor's private call.
    for filename, expected in (
        ('fy-allocator.c', 'c048f38137dff638b81d2a2c0caf6c94f44c438a8a5186a21c5cd772e747acd1'),
        ('fy-allocator.h', '924789c633b084d5c0cf746921650b5b46e48d2d67eb0718340a795136f4b21c'),
        ('fy-allocator-dedup.c', 'b3a835e108a15aeef3cb8a35cbf5c52cf69d6bf26ff082066d99286eedf41bb7'),
        ('fy-allocator-linear.c', 'c452658452fb1d1417baaa619e5b3ed914dbd6bc23e5dcfd760e990ad973afc3'),
        ('fy-allocator-dedup.h', '5e6b33527df91e5cce06ab51d73abc16d796ddfe4b4c871f52da39f9eb5fba1a'),
        ('fy-allocator-linear.h', 'c68643e6061ccc88b25adb9aef05e05228734f675318fb5a612e8b02f6052154'),
        ('fy-allocator-mremap.c', '70b523d3b3b8a09c164febf5e7ed90c44f96fceac647d165185af4494f8ae2e7'),
        ('fy-allocator-mremap.h', '4f5cf6e341962304b17ae5580b7b61e5ac04347382c154297402e78c01cdefc7'),
        ('fy-allocator-malloc.c', '0362be95be6a9784868e663854613698201f70f92dddeb27159cd4025a4693a1'),
        ('fy-allocator-malloc.h', '4caec2589a290ffa74967bb41358e2ad21f770f8ee54a2b6a99fac83bc256f88'),
    ):
        if hashlib.sha256((source / 'src/allocator' / filename).read_bytes()).hexdigest() != expected:
            raise ValueError(f'Review YAML allocator adapter for changed {filename}')
    objects = work / f'libfyaml-{platform_name}'
    overlay = parser_overlay(source, work)
    run('cmake', '-S', source, '-B', objects, '-G', 'Ninja',
        f'-DCMAKE_PROJECT_INCLUDE={overlay.as_posix()}',
        '-DCMAKE_BUILD_TYPE=Release', '-DBUILD_TESTING=OFF', '-DENABLE_NETWORK=OFF',
        '-DBUILD_SHARED_LIBS=ON', '-DENABLE_PORTABLE_TARGET=ON', '-DENABLE_LIBCLANG=OFF')
    run('cmake', '--build', objects, '--target', 'fyaml_static', '--parallel', args.jobs)
    output = work / library
    options = (['-DXL_YAML_BUILD_DLL', '-static-libgcc'] if windows else
               ['-D_POSIX_C_SOURCE=200809L', '-fPIC', '-pthread', '-Wl,-z,defs'])
    sources = ['src/yaml.xl', 'src/stream.xl', 'src/format.xl', 'src/cursor.xl', 'src/diagnostics.xl', 'src/scan.xl', 'src/metadata.xl', 'src/options.xl',
               'src/byte_set.xl', 'src/arena.xl', 'src/sizes.xl', 'src/tree.xl', 'src/path.xl', 'src/walk.xl', 'src/compose.xl', 'src/pool.xl', 'src/blake3.xl']
    if windows:
        # The static upstream archive does not mark its API for PE export.
        direct = {name for unit in sources for name in
                  re.findall(r'extern "(fy_\w+)"', (BINDING / unit).read_text(encoding='utf-8'))}
        adapters = (BINDING / 'include/yaml_tree_abi.h').read_text(encoding='utf-8')
        direct.update(re.findall(r'\breturn (fy_\w+)\(', adapters))
        exports = work / 'yaml.def'
        exports.write_text('EXPORTS\n' + '\n'.join(sorted(direct)) + '\n', encoding='ascii')
        options.append(exports)
    private_headers = [arg for part in ('lib', 'util', 'xxhash', 'thread', 'allocator', 'blake3')
                       for arg in ('-isystem', source / 'src' / part)]
    run('gcc', '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror', '-shared', *options,
        '-isystem', source / 'include', '-isystem', sdk, BINDING / 'native/yaml_binding.c',
        BINDING / 'native/yaml_stream.c', BINDING / 'native/yaml_path.c',
        *private_headers, '-isystem', objects, BINDING / 'native/yaml_preview.c',
        objects / 'libfyaml_static.a', '-lm', '-o', output)

    destination.mkdir(parents=True)
    shutil.copytree(BINDING / 'src', destination / 'src')
    shutil.copytree(BINDING / 'include', destination / 'include')
    public_headers = destination / 'include/libfyaml'
    public_headers.mkdir()
    for header in ('libfyaml-core.h', 'libfyaml-path-exec.h', 'libfyaml-util.h', 'libfyaml-dociter.h',
                   'libfyaml-composer.h', 'libfyaml-vlsize.h', 'libfyaml-allocator.h', 'libfyaml-align.h', 'libfyaml-docbuild.h',
                   'libfyaml-thread.h', 'libfyaml-atomics.h', 'libfyaml-blake3.h'):
        shutil.copy2(source / 'include/libfyaml' / header, public_headers)
    shutil.copytree(BINDING / 'examples', destination / 'examples')
    tests = ['test/boundaries.xl', 'test/stream.xl', 'test/edit.xl', 'test/metadata.xl',
             'test/io_lifetime.xl', 'test/io_failures.xl', 'test/tree.xl', 'test/pointers.xl',
             'test/ypath.xl', 'test/tree_lifetime.xl', 'test/copy_merge.xl', 'test/sort.xl',
             'test/cursor.xl', 'test/reset.xl', 'test/documents.xl', 'test/walk.xl', 'test/replay.xl',
             'test/parser_log.xl', 'test/emitter_log.xl',
             'test/file_output.xl', 'test/file_output_errors.xl',
             'test/display_styles.xl', 'test/display_errors.xl',
             'test/descriptor_input.xl', 'test/descriptor_errors.xl',
             'test/file_modes.xl', 'test/file_json_errors.xl',
             'test/file_input.xl', 'test/file_errors.xl',
             'test/preview.xl', 'test/preview_limits.xl',
             'test/builder.xl', 'test/builder_reset.xl', 'test/diagnostics.xl', 'test/report.xl',
             'test/compose_resolved_batch.xl',
             'test/compose_batch.xl', 'test/compose_batch_errors.xl',
             'test/compose_skip.xl', 'test/compose_skip_errors.xl',
             'test/compose.xl', 'test/compose_lifetime.xl', 'test/compose_alias.xl',
             'test/subtree.xl', 'test/subtree_errors.xl', 'test/lookahead.xl', 'test/lookahead_errors.xl',
             'test/stream_report.xl', 'test/token_classes.xl',
             'test/write_value_comments.xl', 'test/write_value_errors.xl', 'test/write_value_styles.xl',
             'test/write_sequence_comments.xl', 'test/write_sequence_errors.xl', 'test/write_sequence_levels.xl',
             'test/pointer_location.xl', 'test/pointer_offset.xl', 'test/pointer_invalid.xl',
             'test/alias_trailing.xl', 'test/alias_trailing_edges.xl',
             'test/alias_comments.xl',
             'test/edit_comments.xl', 'test/edit_comment_errors.xl',
             'test/write_comments.xl', 'test/write_comment_errors.xl',
             'test/values.xl', 'test/value_errors.xl', 'test/replace_values.xl', 'test/replace_errors.xl',
             'test/references.xl', 'test/reference_errors.xl',
             'test/node_metadata.xl', 'test/metadata_lifetime.xl',
             'test/rename_keys.xl', 'test/rename_errors.xl',
             'test/compare_values.xl', 'test/compare_guards.xl',
             'test/lookup_values.xl', 'test/lookup_lifetime.xl',
             'test/fixed_index.xl', 'test/fixed_index_limits.xl',
             'test/allocator_reset.xl', 'test/allocator_reset_lifetime.xl',
             'test/byte_blocks.xl', 'test/block_bounds.xl',
             'test/group_arenas.xl', 'test/group_arenas_errors.xl',
             'test/mapped_groups.xl', 'test/mapped_groups_errors.xl',
             'test/allocator_usage.xl', 'test/allocator_usage_errors.xl',
             'test/allocation_groups.xl', 'test/group_limits.xl', 'test/group_resize.xl',
             'test/pool_progress.xl', 'test/pool_poll.xl',
             'test/pool.xl', 'test/pool_jobs.xl',
             'test/mixed_pool.xl', 'test/mixed_pool_errors.xl',
             'test/prefix.xl', 'test/prefix_errors.xl',
             'test/remove_pair.xl', 'test/remove_pair_errors.xl',
             'test/blake3.xl', 'test/blake3_files.xl',
             'test/anchor_references.xl', 'test/anchor_reference_errors.xl',
             'test/node_diagnostic.xl', 'test/node_diagnostic_errors.xl',
             'test/writer_body.xl', 'test/writer_body_errors.xl',
             'test/tree_writer.xl', 'test/tree_writer_errors.xl',
             'test/tree_directives.xl', 'test/tree_directive_errors.xl',
             'test/accept_key.xl', 'test/accept_key_errors.xl',
             'test/aligned_arena.xl', 'test/aligned_limits.xl',
             'test/scan_suffix.xl', 'test/scan_suffix_errors.xl',
             'test/scan_prefix.xl', 'test/scan_prefix_errors.xl',
             'test/scan_values.xl', 'test/scan_limits.xl',
             'test/located_log.xl', 'test/located_log_errors.xl',
             'test/fragment.xl', 'test/fragment_errors.xl',
             'test/family.xl', 'test/family_errors.xl',
             'test/write_formats.xl', 'test/write_format_errors.xl',
             'test/write_indexed.xl', 'test/write_indexed_errors.xl',
             'test/write_real.xl', 'test/write_real_errors.xl',
             'test/write_numbers.xl', 'test/write_number_errors.xl',
             'test/tree_builder.xl', 'test/tree_builder_errors.xl',
             'test/tag_spans.xl', 'test/tag_bindings.xl', 'test/event_details.xl', 'test/document_bounds.xl',
             'test/diagnostic_log.xl', 'test/log_boundaries.xl',
             'test/emit_buffer.xl', 'test/bounded_stream.xl',
             'test/size_codec.xl', 'test/size_errors.xl', 'test/byte_set.xl', 'test/byte_set_limits.xl',
             'test/arena.xl', 'test/arena_limits.xl']
    (destination / 'test').mkdir()
    for test in tests:
        shutil.copy2(BINDING / test, destination / 'test')
    shutil.copy2(BINDING / 'README.md', destination)
    shutil.copy2(source / 'LICENSE', destination / 'LICENSE.libfyaml')
    (destination / 'native').mkdir()
    binary = shutil.copy2(output, destination / 'native')
    linkage = f'native/{library}'
    manifest = {
        'format': 'xlang-package-1', 'name': 'yaml', 'version': args.package_version,
        'abiVersion': '1', 'kind': 'demo6-extlib',
        'artifact': {'kind': 'source', 'xlSources': sources,
                     'includeDirs': ['include'], 'xrtModules': []},
        'coverage': {'mode': 'suite', 'tests': tests},
        'links': [linkage], 'loadlibs': [linkage], 'dependencies': [],
        'native': {'singleton': False, 'loadName': library, 'version': VERSION,
                   'linkage': 'dynamic', 'platform': platform_name,
                   'sha256': hashlib.sha256(Path(binary).read_bytes()).hexdigest()},
    }
    (destination / 'xlang.package.json').write_text(json.dumps(manifest, indent=2) + '\n', encoding='utf-8')
    print(destination)


if __name__ == '__main__':
    main()
