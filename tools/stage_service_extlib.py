"""Stage a native extension binding against matching SDK inputs."""

import argparse
from contextlib import ExitStack
import hashlib
import json
from pathlib import Path
import platform
import re
import shutil
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parents[1]


def check_pdfio_runtime(source, headers, library, dependencies, windows):
    # The upstream ABI does not identify the patch that retains temporary
    # dictionary keys. An unpatched runtime can leave a dangling key.
    with tempfile.TemporaryDirectory(prefix='pdfio-runtime-') as directory:
        work = Path(directory)
        for path in (library, *dependencies):
            shutil.copy2(path, work / path.name)
        program = work / ('reference.exe' if windows else 'reference')
        options = ['-static-libgcc'] if windows else ['-Wl,--disable-new-dtags,-rpath,$ORIGIN']
        subprocess.run(['gcc', '-std=c11', '-O2', '-isystem', headers, *options,
                        source / 'test/format_native.c', work / library.name, '-o', program], check=True)
        subprocess.run([program, 'reference.pdf'], cwd=work, check=True, timeout=30,
                       stdout=subprocess.DEVNULL)


def libusb_windows_heap(library):
    imports = subprocess.run(['objdump', '-p', str(library)], check=True,
                             capture_output=True, text=True).stdout
    heaps = set()
    for match in re.finditer(r'DLL Name: (\S+)(.*?)(?=DLL Name:|\Z)', imports, re.DOTALL):
        if re.search(r'\bfree[ \t]*$', match[2], re.MULTILINE):
            dll = match[1].lower()
            heaps.add('ucrtbase.dll' if dll.startswith('api-ms-win-crt-heap-') else dll)
    if len(heaps) == 1:
        heap = heaps.pop()
        if heap in ('ucrtbase.dll', 'msvcrt.dll'):
            return heap
    return None


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('name', choices=('mongodb', 'mysql', 'rabbitmq', 'freetype',
                                         'libusb', 'pdf', 'jieba', 'glad', 'imgui',
                                         'sciter', 'webview'))
    parser.add_argument('--package-root', type=Path, required=True)
    parser.add_argument('--headers', type=Path, action='append', required=True)
    parser.add_argument('--runtime-include', type=Path, help='matching xlang runtime include directory')
    parser.add_argument('--library', type=Path, action='append', default=[])
    parser.add_argument('--source', type=Path, action='append', default=[])
    parser.add_argument('--resource', type=Path, action='append', default=[])
    parser.add_argument('--system-library', action='append', default=[])
    parser.add_argument('--cxx', action='store_true')
    parser.add_argument('--rabbitmq-tls', action='store_true',
                        help='Build RabbitMQ TLS support against a TLS-enabled rabbitmq-c and matching OpenSSL')
    parser.add_argument('--dependency', type=Path, action='append', default=[])
    parser.add_argument('--plugin', type=Path, action='append', default=[],
                        help='Runtime-loadable MariaDB Connector/C authentication plugin')
    parser.add_argument('--notice', type=Path, action='append', required=True)
    parser.add_argument('--native-version', required=True)
    parser.add_argument('--package-version')
    args = parser.parse_args()
    if args.plugin and args.name != 'mysql':
        parser.error('--plugin applies to mysql')
    if args.name == 'mysql' and len(args.library) != 1:
        parser.error('Supply exactly one MariaDB Connector/C runtime library')
    if args.rabbitmq_tls and args.name != 'rabbitmq':
        parser.error('--rabbitmq-tls applies to rabbitmq')
    if not args.library and not args.source and not args.system_library and args.name not in ('sciter', 'jieba'):
        parser.error('Supply a native library, generated source, or platform library')
    if not all(re.fullmatch(r'[a-zA-Z0-9_+.-]+', name) for name in args.system_library):
        parser.error('A system library must be a linker library name')
    host = platform.system()
    if host not in ('Windows', 'Linux') or platform.machine().lower() not in ('x86_64', 'amd64'):
        parser.error('Expected Windows x64 or Linux x86_64')
    windows = host == 'Windows'
    platform_name = 'win_x64' if windows else 'linux_x64'
    bridge = f'xlang_{args.name}.dll' if windows else f'libxlang_{args.name}.so'
    source = ROOT / 'lib/bindings' / args.name
    package = args.package_root.resolve() / args.name
    if package.exists():
        parser.error(f'Use a fresh package root: {package} already exists')
    runtime = [item.absolute() for item in (*args.library, *args.dependency, *args.plugin)]
    notices = [path.resolve(strict=True) for path in args.notice]
    headers = [path.resolve(strict=True) for path in args.headers]
    native_sources = [path.resolve() for path in args.source]
    if args.name == 'imgui':
        if __package__:
            from .generate_imgui_binding import ABI, SOURCES, Binding, read_sdk
        else:
            from generate_imgui_binding import ABI, SOURCES, Binding, read_sdk
        imgui_headers = headers[0]
        if (not args.cxx or len(headers) != 1 or args.library or
                sorted(native_sources) != sorted(imgui_headers / name for name in SOURCES)):
            parser.error('Supply --cxx, the pinned ImGui source directory and all six matching C++ units')
        try:
            imgui_api, imgui_abi, imgui_stats = Binding(read_sdk(imgui_headers)).generate()
        except (ValueError, OSError) as error:
            parser.error(str(error))
    if args.name == 'glad':
        if __package__:
            from .generate_glad_binding import generate, read_sdk
        else:
            from generate_glad_binding import generate, read_sdk
        glad_headers = next((path for path in headers if (path / 'glad/gl.h').is_file()), None)
        if not glad_headers or len(native_sources) != 1 or len(args.library) != 1 or args.cxx:
            parser.error('Supply GLAD 2.0.8 MX headers, its gl.c source and one GLFW runtime library')
        try:
            glad_sdk = read_sdk(glad_headers, native_sources[0])
            glad_c, glad_api, glad_module = generate(glad_sdk, (source / 'src/glad.xl').read_text(encoding='utf-8'))
        except (ValueError, OSError) as error:
            parser.error(str(error))
    if args.name == 'rabbitmq':
        native_sources.extend(source / 'native' / file for file in ('rabbitmq_fields.c', 'rabbitmq_uri.c'))
        if args.rabbitmq_tls:
            native_sources.append(source / 'native/rabbitmq_tls.c')
    if args.name == 'webview':
        webview_header = next((path / 'webview/webview.h' for path in headers
                               if (path / 'webview/webview.h').is_file()), None)
        # The GTK size-status patch only changes the C++ implementation.
        accepted = {'b1ff6e11431d031e5f7917e5301f4bcdf3910a2763a0720abfd291994eee7f7b',
                    'b7ee9f1d01a136d7cb58865cb6154d54cbe0e40392a949ce802268db7ba67d7e'}
        if (args.cxx or len(args.library) != 1 or not webview_header or
                hashlib.sha256(webview_header.read_bytes().replace(b'\r\n', b'\n')).hexdigest() not in accepted):
            parser.error('Supply the pinned webview 0.12.0 header and one webview runtime library')
    if args.name == 'jieba':
        expected = {'DictTrie.hpp': 'b3ba774c2d2fe168145d2f7d8f229009ddfe141baf89daa13196730c9fc96cfc',
                    'KeywordExtractor.hpp': '9686b1d870058c78dc24a4b1090bdb0a4cd06817f808adfdb6191b65c3b0d3d2',
                    'Trie.hpp': '7c7a81dbb9c52541da797977cc23f655c9625699c9997213d8040430c67625e0',
                    'TextRankExtractor.hpp': '3488958765d4db8c37348adf2de782a6325779b6bf1cf50b41b484ca75745c7f'}
        sdk = next((p / 'cppjieba' for p in headers if (p / 'cppjieba/Jieba.hpp').is_file()), None)
        if (not args.cxx or not sdk or any(not (sdk / name).is_file() or
                hashlib.sha256((sdk / name).read_bytes().replace(b'\r\n', b'\n')).hexdigest() != digest
                for name, digest in expected.items())):
            parser.error('Use --cxx and the CppJieba headers prepared by tools/prepare_jieba_sdk.py')
    if args.name in ('freetype', 'libusb', 'pdf', 'rabbitmq', 'sciter', 'mongodb', 'webview', 'jieba'):
        runtime_include = (args.runtime_include or ROOT / 'release' / platform_name / 'include').resolve()
        if not (runtime_include / '__xl_runtime/xrt_decl.h').is_file():
            parser.error(f'Missing xlang runtime declarations in {runtime_include}')
        headers.append(runtime_include)
    if args.name == 'mongodb':
        mongo_suffix = '.dll' if windows else '.so.2'
        required = {'libbson2' + mongo_suffix, 'libmongoc2' + mongo_suffix}
        if {path.name for path in args.library} != required or args.cxx:
            parser.error('Supply the pinned libmongoc2 and libbson2 libraries')
        native_sources.extend(source / 'native' / name for name in
                              ('mongodb_operations.c', 'mongodb_bson.c', 'mongodb_gridfs.c'))
    if args.name == 'freetype':
        freetype_headers = next((path for path in headers if (path / 'ft2build.h').is_file()
                                 and (path / 'freetype/freetype.h').is_file()), None)
        if freetype_headers is None or len(args.library) != 1:
            parser.error('Supply the matching FreeType include root and one FreeType runtime library')
        native_sources.extend(source / f'native/freetype_{name}.c' for name in
                              ('outline', 'raster', 'bitmap', 'variation', 'sfnt', 'cache', 'svg', 'svg_hooks',
                               'metadata', 'metrics', 'attachment'))
    if args.name == 'libusb':
        libusb_header = next((path / 'libusb.h' for path in headers if (path / 'libusb.h').is_file()), None)
        if libusb_header is None:
            parser.error('Supply the matching libusb.h directory through --headers')
        native_sources.extend(source / f'native/libusb_{name}.c' for name in
                              ('async', 'events', 'poll_notifiers', 'supplement', 'device_queries',
                               'logging', 'native_transfer'))
    if args.name == 'pdf':
        pdfio_headers = next((path for path in headers if (path / 'pdfio.h').is_file()
                              and (path / 'pdfio-content.h').is_file()), None)
        if pdfio_headers is None or len(args.library) != 1:
            parser.error('Supply the matching PDFio include root and one PDFio runtime library')
        try:
            check_pdfio_runtime(source, pdfio_headers, args.library[0], args.dependency, windows)
        except (subprocess.CalledProcessError, subprocess.TimeoutExpired) as error:
            parser.error(f'Unable to verify the prepared PDFio 1.6.6 runtime: {error}')
        native_sources.extend(source / 'native' / name for name in ('pdf_write.c', 'pdf_content.c', 'pdf_resources.c',
                                                                      'pdf_fonts.c'))
    if len({bridge, *(path.name for path in runtime)}) != len(runtime) + 1:
        parser.error('Duplicate runtime file name')
    if len({path.name for path in args.notice}) != len(notices):
        parser.error('Use distinct notice-file names')
    language = 'cpp' if args.cxx else 'c'
    binding = source / 'native' / f'{args.name}_binding.{language}'
    if len({path.name for path in args.resource}) != len(args.resource):
        parser.error('Use distinct resource-file names')
    for path in [*runtime, *notices, *native_sources, *args.resource, binding]:
        if not path.is_file():
            parser.error(f'Missing native input: {path}')
    heap = None
    if args.name == 'libusb' and windows and args.library:
        heap = libusb_windows_heap(args.library[0])
    native = package / 'native'
    native.mkdir(parents=True)
    for path in runtime:
        shutil.copy2(path, native / path.name)
    platform_options = (['-DXL_SERVICE_BUILD_DLL', '-static-libgcc'] if windows else
                        ['-D_POSIX_C_SOURCE=200809L', '-fPIC', '-pthread', '-Wl,-z,defs',
                         '-Wl,--disable-new-dtags,-rpath,$ORIGIN'])
    if heap:
        platform_options.append(f'-DXL_USB_HEAP_DLL=L"{heap}"')
    include_options = [option for directory in headers for option in ('-isystem', str(directory))]
    libraries = [str(native / path.name) for path in args.library]
    compiler = ['g++', '-std=c++17'] if args.cxx else ['gcc', '-std=c11']
    if windows and args.cxx:
        platform_options.append('-static-libstdc++')
        if args.name == 'imgui':
            platform_options.append('-DCIMGUI_API=__declspec(dllexport)')
    system_libraries = [f'-l{name}' for name in args.system_library]
    if args.rabbitmq_tls:
        platform_options.append('-DXL_RABBITMQ_TLS')
        if not windows:
            system_libraries.extend(('-l:libssl.so.3', '-l:libcrypto.so.3'))
    with ExitStack() as stack:
        if args.name == 'glad':
            generated = Path(stack.enter_context(tempfile.TemporaryDirectory(prefix='xl-glad-')))
            (generated / 'glad_core.inc').write_text(glad_c, encoding='utf-8', newline='\n')
            include_options[:0] = ['-I', str(generated)]
        subprocess.run([*compiler, '-O2', '-Wall', '-Wextra', '-Werror', '-shared', *platform_options,
                        *include_options, str(binding), *map(str, native_sources),
                        *libraries, *system_libraries,
                        '-o', str(native / bridge)], check=True)
    shutil.copytree(source / 'src', package / 'src')
    shutil.copytree(source / 'examples', package / 'examples')
    shutil.copytree(source / 'test', package / 'test')
    if (source / 'include').is_dir():
        shutil.copytree(source / 'include', package / 'include')
    if args.name == 'imgui':
        (package / 'src/binding.xl').write_text(imgui_api, encoding='utf-8', newline='\n')
        (package / 'include').mkdir(exist_ok=True)
        (package / 'include' / ABI).write_text(imgui_abi, encoding='utf-8', newline='\n')
        for header in ('dcimgui.h', 'imconfig.h'):
            shutil.copy2(imgui_headers / header, package / 'include' / header)
    if args.name == 'glad':
        (package / 'src/glad.xl').write_text(glad_module, encoding='utf-8', newline='\n')
        (package / 'src/core.xl').write_text(glad_api, encoding='utf-8', newline='\n')
        for header in ('glad/gl.h', 'KHR/khrplatform.h'):
            dest = package / 'include' / header
            dest.parent.mkdir(exist_ok=True)
            shutil.copy2(glad_headers / header, dest)
    if args.name == 'freetype':
        shutil.copy2(freetype_headers / 'ft2build.h', package / 'include/ft2build.h')
        shutil.copytree(freetype_headers / 'freetype', package / 'include/freetype')
    if args.name == 'libusb':
        shutil.copy2(libusb_header, package / 'include/libusb.h')
    if args.name == 'pdf':
        for header in ('pdfio.h', 'pdfio-content.h'):
            shutil.copy2(pdfio_headers / header, package / 'include' / header)
    if args.resource:
        (package / 'resources').mkdir()
        for path in args.resource:
            shutil.copy2(path, package / 'resources' / path.name)
    shutil.copy2(source / 'README.md', package)
    (package / 'notices').mkdir()
    for original, path in zip(args.notice, notices):
        shutil.copy2(path, package / 'notices' / original.name)

    hashes = {path.name: hashlib.sha256(path.read_bytes()).hexdigest() for path in sorted(native.iterdir())}
    spec = f'native/{bridge}'
    default_versions = {'freetype': '2.17.0', 'libusb': '2.16.0', 'pdf': '2.10.0', 'rabbitmq': '2.9.0',
                        'sciter': '2.14.0', 'webview': '2.3.0', 'mysql': '2.1.1', 'glad': '2.1.0',
                        'imgui': '2.1.0', 'mongodb': '2.1.0', 'jieba': '2.4.0'}
    package_version = args.package_version or default_versions.get(args.name, '2.0.0')
    manifest = {
        'format': 'xlang-package-1', 'name': args.name, 'version': package_version,
        'abiVersion': '1', 'kind': 'demo6-extlib',
        'artifact': {'kind': 'source', 'xlSources': [f'src/{args.name}.xl'], 'xrtModules': []},
        'coverage': {'mode': 'suite', 'tests': ['test/integration.xl']},
        'links': [spec], 'loadlibs': [spec], 'dependencies': [],
        'native': {'singleton': True, 'loadName': bridge, 'version': args.native_version,
                   'linkage': 'dynamic', 'platform': platform_name, 'sha256': hashes[bridge]},
    }
    if (package / 'include').is_dir():
        manifest['artifact']['includeDirs'] = ['include']
    if args.name == 'jieba':
        manifest['artifact']['xlSources'].extend(('src/dictionary.xl', 'src/model.xl', 'src/unicode.xl',
                                                 'src/segments.xl', 'src/trie.xl'))
        manifest['coverage']['tests'].extend(('examples/dictionary.xl', 'test/dictionary.xl',
                                              'test/graph.xl', 'test/dictionary_errors.xl',
                                              'examples/segments.xl', 'test/model.xl', 'test/segments.xl',
                                              'test/unicode.xl', 'test/extractors.xl', 'test/segment_errors.xl',
                                              'test/trie.xl'))
    if args.name == 'mongodb':
        bson_spec = f'native/libbson2{mongo_suffix}'
        manifest['links'].append(bson_spec)
        manifest['loadlibs'].append(bson_spec)
        manifest['artifact']['xlSources'].extend(('src/cursor.xl', 'src/document.xl', 'src/gridfs.xl'))
        manifest['coverage']['tests'].extend(('examples/aggregate.xl', 'test/crud.xl', 'test/pool.xl',
                                              'test/cursors.xl', 'test/sessions.xl', 'test/changes.xl',
                                              'examples/bson.xl', 'test/bson.xl', 'test/documents.xl', 'test/gridfs.xl',
                                              'test/lifetime.xl'))
    if args.name == 'imgui':
        manifest['artifact']['xlSources'].append('src/binding.xl')
        manifest['coverage']['tests'].extend(('examples/widgets.xl', 'test/abi.xl',
                                              'test/input.xl', 'test/lifetime.xl', 'test/draw.xl'))
        manifest['native']['imgui'] = imgui_stats
    if args.name == 'glad':
        manifest['artifact']['xlSources'].extend(('src/core.xl', 'src/memory.xl'))
        manifest['coverage']['tests'].extend(('examples/triangle.xl', 'test/buffers.xl',
                                              'test/resolver.xl', 'test/memory.xl', 'test/lifetime.xl'))
        manifest['native']['glad'] = {'api': 'gl:core=3.3', 'extensions': [], 'mx': True,
                                      'commands': len(glad_sdk[0]), 'constants': len(glad_sdk[2])}
    if args.name == 'mysql':
        vendor_link = f'native/{args.library[0].name}'
        manifest['links'].append(vendor_link)
        manifest['loadlibs'].append(vendor_link)
        manifest['artifact']['xlSources'].extend(('src/statement.xl', 'src/fields.xl'))
        manifest['coverage']['tests'].extend(('examples/prepared_query.xl', 'test/prepared.xl',
                                              'test/statement_attributes.xl', 'test/statement_lifetime.xl',
                                              'test/transactions.xl'))
    if args.name == 'freetype':
        manifest['artifact']['xlSources'].extend(('src/face_types.xl', 'src/constants.xl',
                                                  'src/glyph_images.xl', 'src/outlines.xl', 'src/raster.xl',
                                                  'src/stroker.xl', 'src/bitmap.xl', 'src/color.xl',
                                                  'src/variation.xl', 'src/sfnt.xl', 'src/sfnt_constants.xl',
                                                  'src/cache.xl', 'src/svg.xl', 'src/library.xl',
                                                  'src/metadata.xl', 'src/metadata_constants.xl', 'src/metrics.xl',
                                                  'src/computations.xl', 'src/lcd.xl', 'src/attachment.xl',
                                                  'src/sizes.xl'))
        manifest['coverage']['tests'].extend(('examples/face.xl', 'test/face.xl',
                                              'examples/glyph_image.xl', 'test/glyph_images.xl',
                                              'examples/outline.xl', 'test/outline.xl',
                                              'examples/raster.xl', 'test/raster.xl',
                                              'examples/stroker.xl', 'test/stroker.xl',
                                              'examples/bitmap.xl', 'test/bitmap.xl',
                                              'examples/color.xl', 'test/color.xl',
                                              'examples/variation.xl', 'test/variation.xl',
                                              'examples/sfnt.xl', 'test/sfnt.xl',
                                              'examples/cache.xl', 'test/cache.xl',
                                              'examples/svg.xl', 'test/svg.xl',
                                              'examples/svg_hooks.xl', 'test/svg_hooks.xl',
                                              'examples/metadata.xl', 'test/metadata.xl',
                                              'examples/metrics.xl', 'test/metrics.xl',
                                              'examples/computations.xl', 'test/computations.xl',
                                              'examples/lcd.xl', 'test/lcd.xl',
                                              'examples/attachment.xl', 'test/attachment.xl',
                                              'examples/sizes.xl', 'test/sizes.xl'))
        vendor_link = f'native/{args.library[0].name}'
        manifest['links'].append(vendor_link)
        manifest['loadlibs'].append(vendor_link)
    if args.name == 'webview':
        manifest['coverage']['tests'].extend(('test/status.xl', 'examples/synchronous.xl',
                                              'test/synchronous.xl', 'test/binding_scope.xl',
                                              'test/callback_errors.xl', 'test/worker.xl'))
    if args.name == 'pdf':
        manifest['artifact']['xlSources'].extend(('src/objects.xl', 'src/containers.xl', 'src/streams.xl',
                                                 'src/writing.xl', 'src/content.xl', 'src/resources.xl', 'src/fonts.xl',
                                                 'src/document_options.xl', 'src/io.xl', 'src/format.xl'))
        manifest['coverage']['tests'].extend(('test/object_graph.xl', 'test/writing.xl', 'test/drawing.xl',
                                             'test/resources.xl', 'test/fonts.xl', 'test/document_options.xl',
                                             'test/metadata_text.xl', 'test/copying.xl', 'test/tokens.xl',
                                             'test/dictionary_visit.xl', 'test/output.xl', 'test/document_io.xl',
                                             'test/format.xl', 'test/format_errors.xl'))
        vendor_link = f'native/{args.library[0].name}'
        manifest['links'].append(vendor_link)
        manifest['loadlibs'].append(vendor_link)
    if args.name == 'rabbitmq':
        manifest['artifact']['xlSources'].extend(('src/fields.xl', 'src/properties.xl', 'src/consumer.xl',
                                                'src/returns.xl', 'src/connection.xl', 'src/uri.xl'))
        manifest['coverage']['tests'].extend(('examples/routing.xl', 'test/topology.xl',
                                              'examples/channels.xl', 'test/channels.xl',
                                              'examples/publisher.xl', 'test/publisher.xl',
                                              'test/transactions.xl', 'examples/arguments.xl',
                                              'test/fields.xl', 'test/arguments.xl',
                                              'examples/properties.xl', 'test/properties.xl',
                                              'examples/consume.xl', 'test/consumers.xl',
                                              'examples/returns.xl', 'test/returns.xl', 'test/recover.xl',
                                              'test/connect_options.xl', 'examples/uri.xl', 'test/uri.xl'))
        if args.rabbitmq_tls:
            manifest['coverage']['tests'].extend(('examples/tls.xl', 'test/tls.xl', 'test/uri_tls.xl'))
    if args.name == 'sciter':
        manifest['artifact']['xlSources'].extend(('src/dom.xl', 'src/events.xl'))
        manifest['coverage']['tests'].extend(('examples/values.xl', 'test/values.xl',
                                              'examples/value_mutation.xl', 'test/value_mutation.xl',
                                              'test/window_unwind.xl', 'examples/invoke.xl',
                                              'test/invoke.xl', 'test/invoke_errors.xl',
                                              'examples/enumeration.xl', 'test/enumeration.xl',
                                              'examples/native_functor.xl', 'test/native_functor.xl',
                                              'test/native_functor_loop.xl', 'examples/functor_release.xl',
                                              'test/functor_release.xl', 'test/functor_release_loop.xl',
                                              'examples/window_configuration.xl', 'test/window_configuration.xl',
                                              'examples/dom.xl', 'test/dom.xl',
                                              'examples/dom_attributes.xl', 'test/dom_attributes.xl',
                                              'examples/dom_selectors.xl', 'test/dom_selectors.xl',
                                              'examples/dom_tree.xl', 'test/dom_tree.xl',
                                              'examples/dom_layout.xl', 'test/dom_layout.xl',
                                              'examples/dom_events.xl', 'test/dom_events.xl',
                                              'test/dom_event_loop_classic.xl', 'test/dom_event_loop_standard.xl',
                                              'test/event_payloads.xl'))
    if args.name == 'libusb':
        manifest['native']['transferBufferAllocator'] = heap if windows else 'libc'
        manifest['artifact']['xlSources'].extend(('src/descriptors.xl', 'src/sync_io.xl', 'src/async_io.xl',
                                                  'src/events.xl', 'src/supplemental_descriptors.xl',
                                                  'src/device_queries.xl', 'src/advanced_io.xl',
                                                  'src/context_options.xl', 'src/logging.xl',
                                                  'src/constants.xl', 'src/control_setup.xl',
                                                  'src/native_transfer.xl'))
        manifest['coverage']['tests'].extend(('test/descriptors.xl', 'test/events.xl', 'test/hotplug_host.xl',
                                              'test/event_locks.xl', 'test/supplemental_descriptors.xl',
                                              'test/device_queries.xl', 'test/advanced_io_host.xl',
                                              'test/context_options_host.xl', 'examples/logging.xl',
                                              'examples/shared_default.xl', 'examples/control_setup.xl',
                                              'examples/native_transfer.xl'))
        vendor_links = [f'native/{path.name}' for path in args.library]
        manifest['links'].extend(vendor_links)
        manifest['loadlibs'].extend(vendor_links)
    (package / 'xlang.package.json').write_text(json.dumps(manifest, indent=2) + '\n', encoding='utf-8')
    print(json.dumps({'package': str(package), 'runtime_sha256': hashes}, indent=2))


if __name__ == '__main__':
    main()
