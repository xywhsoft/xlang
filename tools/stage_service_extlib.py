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


def imgui_collection(fixtures):
    """Combine the two padded project fonts so face selection changes the outline of A."""
    from struct import pack, pack_into, unpack_from

    data = bytearray(pack('>4s4I', b'ttcf', 0x10000, 2, 0, 0))
    for index, name in enumerate(('metadata_cid.otf', 'metrics_fixture.ttf')):
        font = bytearray((fixtures / name).read_bytes())
        base = len(data)
        pack_into('>I', data, 12 + 4 * index, base)
        for i in range(unpack_from('>H', font, 4)[0]):
            entry = 12 + 16 * i
            offset = unpack_from('>I', font, entry + 8)[0]
            if font[entry:entry + 4] == b'head':
                pack_into('>I', font, offset + 8, 0)  # No standalone font checksum inside a collection.
            pack_into('>I', font, entry + 8, base + offset)
        data.extend(font)
        data.extend(bytes(-len(data) % 4))
    (fixtures / 'labels.ttc').write_bytes(data)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('name', choices=('mongodb', 'mysql', 'rabbitmq', 'freetype',
                                         'libusb', 'pdf', 'jieba', 'glad', 'imgui',
                                         'sciter', 'webview'))
    parser.add_argument('--package-root', type=Path, required=True)
    parser.add_argument('--headers', type=Path, action='append', required=True)
    parser.add_argument('--runtime-include', type=Path, help='matching xlang runtime include directory')
    parser.add_argument('--library', type=Path, action='append', default=[])
    parser.add_argument('--glad-core-reference', type=Path,
                        help='Pinned full core gl.h for comparison with a compatibility profile')
    parser.add_argument('--source', type=Path, action='append', default=[])
    parser.add_argument('--resource', type=Path, action='append', default=[])
    parser.add_argument('--system-library', action='append', default=[])
    parser.add_argument('--cxx', action='store_true')
    parser.add_argument('--webview-diagnostics', action='store_true',
                        help='Use the webview 0.12.0 runtime built with webview_runtime.cc')
    parser.add_argument('--imgui-desktop', action='store_true',
                        help='Build the GLFW and OpenGL3 backends alongside the ImGui core')
    parser.add_argument('--rabbitmq-tls', action='store_true',
                        help='Build RabbitMQ TLS support against a TLS-enabled rabbitmq-c and matching OpenSSL')
    parser.add_argument('--dependency', type=Path, action='append', default=[])
    parser.add_argument('--plugin', type=Path, action='append', default=[],
                        help='Runtime-loadable MariaDB Connector/C authentication plugin')
    parser.add_argument('--notice', type=Path, action='append', required=True)
    parser.add_argument('--native-version', required=True)
    parser.add_argument('--package-version')
    args = parser.parse_args()
    if args.glad_core_reference and args.name != 'glad':
        parser.error('--glad-core-reference applies to glad')
    if args.plugin and args.name != 'mysql':
        parser.error('--plugin applies to mysql')
    if args.name == 'mysql' and len(args.library) != 1:
        parser.error('Supply exactly one MariaDB Connector/C runtime library')
    if args.webview_diagnostics and args.name != 'webview':
        parser.error('--webview-diagnostics applies to webview')
    if args.imgui_desktop and args.name != 'imgui':
        parser.error('--imgui-desktop applies to imgui')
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
            from .generate_imgui_binding import ABI, SOURCES, Binding, desktop_module, desktop_sources, read_sdk
        else:
            from generate_imgui_binding import ABI, SOURCES, Binding, desktop_module, desktop_sources, read_sdk
        imgui_headers = headers[0]
        if (not args.cxx or len(headers) != 1 + int(args.imgui_desktop) or len(args.library) != int(args.imgui_desktop) or
                sorted(native_sources) != sorted(imgui_headers / name for name in SOURCES)):
            parser.error('Supply --cxx, the pinned ImGui source directory and all six matching C++ units')
        try:
            imgui_api, imgui_abi, imgui_stats = Binding(read_sdk(imgui_headers)).generate()
            native_sources.extend((source / 'native/imgui_clipper.cpp', source / 'native/imgui_text.cpp',
                                   source / 'native/imgui_clipboard.cpp', source / 'native/imgui_fonts.cpp',
                                   source / 'native/imgui_popups.cpp'))
            if args.imgui_desktop:
                if 'glfw-LICENSE' not in {path.name for path in notices}:
                    parser.error('Supply the matching glfw-LICENSE notice for the desktop build')
                native_sources.extend(desktop_sources(imgui_headers, headers[1], args.library[0], windows))
                native_sources.append(source / 'native/imgui_desktop.cpp')
                imgui_module = desktop_module(source)
                imgui_stats['backends'] = ['glfw', 'opengl3']
        except (ValueError, OSError) as error:
            parser.error(str(error))
    if args.name == 'glad':
        if __package__:
            from .generate_glad_binding import generate, profile, read_sdk
        else:
            from generate_glad_binding import generate, profile, read_sdk
        glad_headers = next((path for path in headers if (path / 'glad/gl.h').is_file()), None)
        if not glad_headers or len(native_sources) != 1 or len(args.library) != 1 or args.cxx:
            parser.error('Supply GLAD 2.0.8 MX headers, its gl.c source and one GLFW runtime library')
        try:
            glad_sdk = read_sdk(glad_headers, native_sources[0], args.glad_core_reference)
            glad_c, glad_api, glad_module = generate(glad_sdk, (source / 'src/glad.xl').read_text(encoding='utf-8'))
        except (ValueError, OSError) as error:
            parser.error(str(error))
    if args.name == 'rabbitmq':
        if __package__:
            from .rabbitmq_wire import constant_checks, generate as generate_wire
        else:
            from rabbitmq_wire import constant_checks, generate as generate_wire
        framing = next((path / 'rabbitmq-c/framing.h' for path in headers
                        if (path / 'rabbitmq-c/framing.h').is_file()), None)
        if not framing:
            parser.error('Supply the pinned rabbitmq-c 0.18.1 include directory')
        wire_c, wire_constants, wire_cases, wire_stats = generate_wire(framing)
        wire_c += constant_checks(source / 'src', wire_constants)
        native_sources.extend(source / 'native' / file for file in
                              ('rabbitmq_fields.c', 'rabbitmq_uri.c', 'rabbitmq_wire.c'))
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
        expected = {'HMMModel.hpp': '184b75872b5ec7e12435a92512f56aacc025563bfaed10657846bf94d0c6fe96',
                    'Jieba.hpp': '58a4643a35219f26156b0b616bd0b9484063182bae1b95f191e557c0dc143b42',
                    'SegmentBase.hpp': '7bace327c7b436f0943a14600c9147fe0a16c608ffed268423687b66b07b0263',
                    'DictTrie.hpp': '48941c0272c04c56f33320361cec40a9097a44d7514adc61a54d2559070e452a',
                    'KeywordExtractor.hpp': 'a711eaca8b82cd462c3a179bc4cb75f0f7f019336f3f5f57f6547166647c0010',
                    'Trie.hpp': 'dc60a62f8edb48a3fd3fec7e6674b9a502f8ed406917bbf95fce9ec59ee22a2b',
                    'TextRankExtractor.hpp': '4dda1a69ecc9435d9812f30d47a3516a7994cfe814b9e9718790151d8dd7e242'}
        sdk = next((p / 'cppjieba' for p in headers if (p / 'cppjieba/Jieba.hpp').is_file()), None)
        vector = next((p / 'limonp/LocalVector.hpp' for p in headers if (p / 'limonp/LocalVector.hpp').is_file()), None)
        if (not vector or hashlib.sha256(vector.read_bytes().replace(b'\r\n', b'\n')).hexdigest() !=
                'f4a1d4f7edc8a6f155c09ce91f36802dfe851f788402b7fe5313fedc0b42f320'):
            parser.error('Supply the limonp headers from tools/prepare_jieba_sdk.py')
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
                              ('mongodb_operations.c', 'mongodb_bson.c', 'mongodb_gridfs.c', 'mongodb_bulk.c',
                               'mongodb_policy.c', 'mongodb_stream.c', 'mongodb_socket.c',
                               'mongodb_net_stream.c',
                               'mongodb_monitor.c', 'mongodb_namespace.c',
                               'mongodb_modify.c', 'mongodb_vector.c'))
    if args.name == 'freetype':
        freetype_headers = next((path for path in headers if (path / 'ft2build.h').is_file()
                                 and (path / 'freetype/freetype.h').is_file()), None)
        if freetype_headers is None or len(args.library) != 1:
            parser.error('Supply the matching FreeType include root and one FreeType runtime library')
        native_sources.extend(source / f'native/freetype_{name}.c' for name in
                              ('outline', 'raster', 'bitmap', 'variation', 'sfnt', 'cache', 'svg', 'svg_hooks',
                               'metadata', 'metrics', 'attachment', 'validation', 'stream', 'list'))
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
    if args.webview_diagnostics:
        platform_options.append('-DXL_WEBVIEW_DIAGNOSTICS')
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
    if not windows and args.name == 'glad':
        system_libraries.append('-ldl')
    if windows and args.name in ('mongodb', 'mysql', 'rabbitmq'):
        system_libraries.append('-lws2_32')
    if args.imgui_desktop:
        platform_options.append('-DXL_IMGUI_DESKTOP')
        system_libraries.extend(['-lopengl32'] if windows else ['-l:libGL.so.1', '-ldl'])
    if args.rabbitmq_tls:
        platform_options.append('-DXL_RABBITMQ_TLS')
        if not windows:
            system_libraries.extend(('-l:libssl.so.3', '-l:libcrypto.so.3'))
    with ExitStack() as stack:
        if args.name == 'rabbitmq':
            generated = Path(stack.enter_context(tempfile.TemporaryDirectory(prefix='xl-rabbitmq-')))
            (generated / 'rabbitmq_layouts.inc').write_text(wire_c, encoding='utf-8', newline='\n')
            include_options[:0] = ['-I', str(generated)]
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
        desktop_cases = ('examples/desktop.xl', 'test/desktop.xl', 'test/desktop_clip.xl',
                         'test/desktop_components.xl', 'test/desktop_vertical.xl',
                         'test/desktop_plots.xl', 'test/desktop_colors.xl', 'test/desktop_drag.xl',
                         'test/desktop_sort_order.xl',
                         'test/desktop_column_layout.xl',
                         'test/desktop_table_colors.xl',
                         'test/desktop_wrap.xl',
                         'test/desktop_layout.xl', 'test/desktop_styles.xl', 'test/desktop_sliders.xl', 'test/desktop_popup.xl', 'test/desktop_scalar.xl',
                         'test/desktop_font_stack.xl', 'test/desktop_font_faces.xl',
                         'test/desktop_fonts.xl', 'test/desktop_font_data.xl',
                         'examples/replenishment.xl', 'examples/palette.xl',
                         'examples/dispatch.xl', 'examples/dispatch_board.xl',
                         'test/desktop_image.xl', 'test/desktop_image_lifetime.xl',
                         'test/desktop_textures.xl', 'test/desktop_canvas.xl', 'examples/bay_preview.xl',
                         'test/desktop_hooks.xl', 'examples/zone_capture.xl',
                         'examples/route_heatmap.xl', 'test/desktop_regions.xl',
                         'test/desktop_region_input.xl',
                         'test/desktop_region_errors.xl', 'examples/icon_strip.xl',
                         'test/desktop_pixels.xl', 'test/desktop_pixels_errors.xl',
                         'examples/inspection_sample.xl')
        if args.imgui_desktop:
            (package / 'src/imgui.xl').write_text(imgui_module, encoding='utf-8', newline='\n')
        else:
            for path in desktop_cases:
                (package / path).unlink()
        (package / 'src/binding.xl').write_text(imgui_api, encoding='utf-8', newline='\n')
        (package / 'include').mkdir(exist_ok=True)
        (package / 'include' / ABI).write_text(imgui_abi, encoding='utf-8', newline='\n')
        for header in ('dcimgui.h', 'imconfig.h'):
            shutil.copy2(imgui_headers / header, package / 'include' / header)
    if args.name == 'glad':
        (package / 'src/glad.xl').write_text(glad_module, encoding='utf-8', newline='\n')
        (package / 'src/core.xl').write_text(glad_api, encoding='utf-8', newline='\n')
        glad_version = profile(glad_sdk[1])
        glad_profile = 'compatibility' if args.glad_core_reference else 'core'
        if glad_profile == 'core':
            for path in ('examples/rack_signal.xl', 'test/compatibility.xl'):
                (package / path).unlink()
        glad_extensions = ['GL_' + flag for flag in glad_sdk[3]]
        if 'GL_EXT_texture_compression_s3tc' not in glad_extensions:
            for path in ('examples/texture_budget.xl', 'examples/driver_features.xl', 'test/catalog.xl'):
                (package / path).unlink()
        if not glad_extensions:
            for path in ('examples/texture_quality.xl', 'test/extensions.xl', 'test/residency.xl'):
                (package / path).unlink()
        if glad_version == '3.3':
            for path in ('test/compute_program.xl', 'test/compute_errors.xl', 'examples/tote_totals.xl',
                         'examples/compute.xl', 'examples/debug_log.xl', 'test/core4.xl',
                         'examples/debug_events.xl', 'examples/frame_budget.xl',
                         'test/debug_queue.xl', 'test/debug_lifetime.xl'):
                (package / path).unlink()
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
    if args.name == 'imgui' and not args.imgui_desktop:
        # Retain the desktop instructions without linking to omitted examples.
        guide = package / 'README.md'
        content = re.sub(r'\[([^\]\n]+)\]\((examples/\w+\.xl)\)',
                         lambda m: f'{m[1]} (`{m[2]}`)' if m[2] in desktop_cases else m[0],
                         guide.read_text(encoding='utf-8'))
        guide.write_text(content, encoding='utf-8', newline='\n')
    (package / 'notices').mkdir()
    for original, path in zip(args.notice, notices):
        shutil.copy2(path, package / 'notices' / original.name)

    hashes = {path.name: hashlib.sha256(path.read_bytes()).hexdigest() for path in sorted(native.iterdir())}
    spec = f'native/{bridge}'
    default_versions = {'freetype': '2.28.0', 'libusb': '2.21.1', 'pdf': '2.21.0', 'rabbitmq': '2.20.1',
                        'sciter': '2.45.2', 'webview': '2.17.0', 'mysql': '2.42.0', 'glad': '2.1.7',
                        'imgui': '2.44.0', 'mongodb': '2.76.0', 'jieba': '2.21.0'}
    if args.name == 'glad' and glad_version == '4.6':
        default_versions['glad'] = ('2.20.0' if glad_profile == 'compatibility' else
                                    '2.7.6' if len(glad_extensions) == 619 else
                                    '2.4.8' if glad_extensions else '2.3.8')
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
        # Exercise a Windows dictionary on both hosts regardless of checkout settings.
        (package / 'test/crlf-words.utf8').write_bytes("紫晶航星站 5000 station\r\n青空星港 5000 harbor\r\n".encode())
        (package / 'test/词典-𠮷.utf8').write_bytes("  # header\r\n\r\n  苹果 12 n  \r\n青\0空\n最后一行".encode())
        (package / 'test/crlf-stop.utf8').write_bytes("南京市\r\n".encode())
        (package / 'test/bad-user-number.utf8').write_bytes("截断 25\0oops n\r\n保留 30 n\r\n".encode())
        malformed_idf = package / 'test/embedded-zero.idf'
        malformed_idf.write_bytes(b'alpha 3\r\nbeta 2\0junk\r\n')
        if not malformed_idf.is_file() or b'\0junk' not in malformed_idf.read_bytes():
            parser.error('Missing binary IDF fixture')
        manifest['artifact']['xlSources'].extend(('src/dictionary.xl', 'src/model.xl', 'src/unicode.xl',
                                                 'src/segments.xl', 'src/trie.xl', 'src/input.xl'))
        manifest['coverage']['tests'].extend(('examples/dictionary.xl', 'test/dictionary.xl',
                                              'test/graph.xl', 'test/dictionary_errors.xl',
                                              'examples/segments.xl', 'test/model.xl', 'test/segments.xl',
                                              'test/unicode.xl', 'test/extractors.xl', 'test/segment_errors.xl',
                                              'test/trie.xl', 'examples/index_text.xl', 'test/counted_text.xl',
                                              'examples/taxonomy.xl', 'test/dictionary_views.xl',
                                              'examples/dictionary_review.xl', 'test/input.xl',
                                              'test/input_errors.xl', 'examples/highlights.xl',
                                              'test/rune_bytes.xl', 'test/word_ranges.xl',
                                              'examples/search_trace.xl', 'test/diagnostics.xl',
                                              'examples/weight_update.xl', 'test/weight_input.xl',
                                              'test/weight_reload.xl', 'examples/ticket_keywords.xl',
                                              'test/idf_weights.xl', 'test/idf_errors.xl',
                                              'examples/route_terms.xl', 'test/frequency.xl',
                                              'test/frequency_errors.xl', 'examples/route_rules.xl',
                                              'test/trie_prune.xl', 'test/trie_depth.xl',
                                              'test/chunk_input.xl', 'test/chunk_errors.xl', 'examples/import_terms.xl',
                                              'test/custom_tags.xl', 'test/custom_tag_lifetime.xl',
                                              'examples/scan_fields.xl',
                                              'test/separators.xl', 'examples/bin_code.xl',
                                              'test/dictionary_refresh.xl', 'test/dictionary_cache.xl',
                                              'examples/route_snapshot.xl',
                                              'test/retained_dictionary.xl', 'test/retained_dictionary_errors.xl',
                                              'examples/dispatch_terms.xl',
                                              'test/line_limit.xl', 'test/chunk_limit.xl',
                                              'examples/term_intake.xl',
                                              'test/source_rows.xl', 'test/chunk_rows.xl',
                                              'examples/intake_report.xl',
                                              'test/word_edits.xl', 'examples/unit_labels.xl'))
    if args.name == 'mongodb':
        bson_spec = f'native/libbson2{mongo_suffix}'
        manifest['links'].append(bson_spec)
        manifest['loadlibs'].append(bson_spec)
        manifest['artifact']['xlSources'].extend(('src/uri.xl', 'src/cursor.xl', 'src/utf8.xl', 'src/numbers.xl', 'src/object_id.xl', 'src/document.xl', 'src/field_index.xl', 'src/gridfs.xl', 'src/grid_store.xl',
                                                  'src/bulk.xl', 'src/batch.xl', 'src/buffer.xl', 'src/projection.xl',
                                                  'src/policy.xl', 'src/streams.xl', 'src/socket.xl',
                                                  'src/oidc.xl',
                                                  'src/socket_stream.xl',
                                                  'src/monitor.xl', 'src/structured_log.xl',
                                                  'src/classic_log.xl',
                                              'src/namespace.xl',
                                                  'src/modify.xl', 'src/vector.xl', 'src/array_builder.xl', 'src/session.xl',
                                                  'src/server_api.xl'))
        manifest['coverage']['tests'].extend(('examples/aggregate.xl', 'test/crud.xl', 'test/pool.xl',
                                              'test/pool_wait.xl', 'test/pool_wait_errors.xl', 'examples/packing_lane.xl',
                                              'test/cursors.xl', 'test/sessions.xl', 'test/changes.xl',
                                              'examples/bson.xl', 'test/bson.xl', 'test/documents.xl', 'test/gridfs.xl',
                                              'test/lifetime.xl', 'examples/bulk_inventory.xl', 'test/bulk.xl',
                                              'test/bulk_errors.xl', 'test/bulk_sessions.xl', 'examples/replica_report.xl',
                                              'test/policy.xl', 'test/pool_policy.xl', 'test/servers.xl',
                                              'test/write_concern.xl', 'examples/bson_batches.xl',
                                              'test/bson_streams.xl', 'test/bson_stream_errors.xl',
                                              'test/reader_switch.xl', 'test/reader_switch_errors.xl',
                                              'examples/shift_handoff.xl',
                                              'test/projection.xl', 'test/projection_errors.xl',
                                              'examples/dispatch_label.xl',
                                              'test/error_labels.xl', 'test/reply_labels.xl',
                                              'examples/retry_review.xl',
                                              'test/key_bytes.xl', 'test/key_byte_errors.xl',
                                              'test/text_ranges.xl', 'examples/scan_lot.xl',
                                              'test/bson_pipe.xl', 'test/json_pipe.xl',
                                              'examples/receive_pipe.xl',
                                              'test/bson_owned_pipe.xl', 'test/json_owned_pipe.xl',
                                              'examples/scan_dispatches.xl',
                                              'test/stream_initiator.xl', 'test/stream_initiator_errors.xl',
                                              'test/stream_initiator_scope.xl', 'examples/shipment_channel.xl',
                                              'test/bson_archive.xl', 'test/bson_archive_limits.xl',
                                              'test/bson_archive_errors.xl', 'examples/count_receipts.xl',
                                              'test/buffer_trim.xl', 'test/buffer_trim_errors.xl',
                                              'examples/close_manifest.xl',
                                              'test/tls_handshake.xl', 'test/tls_guards.xl',
                                              'test/tls_timeout.xl', 'examples/dispatch_gate.xl',
                                              'test/tls_clients.xl', 'test/tls_conflicts.xl',
                                              'examples/secure_dispatch.xl',
                                              'test/cursor_target.xl', 'test/cursor_target_errors.xl',
                                              'examples/pick_routes.xl',
                                              'test/binary_numbers.xl', 'test/binary_floats.xl',
                                              'test/binary_bounds.xl', 'examples/sensor_packet.xl',
                                              'test/id_list.xl', 'test/id_order.xl',
                                              'test/id_list_errors.xl', 'examples/resume_labels.xl',
                                              'test/field_index.xl', 'test/indexed_scalars.xl',
                                              'test/field_index_errors.xl', 'examples/reconcile_scans.xl',
                                              'test/oidc.xl', 'test/oidc_pool.xl',
                                              'test/oidc_errors.xl', 'examples/dispatch_identity.xl',
                                              'test/client_reset.xl', 'test/session_reset.xl',
                                              'test/reset_during_transaction.xl', 'examples/worker_snapshot.xl',
                                              'test/file_streams.xl', 'test/file_stream_errors.xl',
                                              'examples/merge_scans.xl',
                                              'test/sockets.xl', 'test/socket_errors.xl', 'examples/scan_relay.xl',
                                              'test/net_streams.xl', 'test/net_stream_errors.xl',
                                              'examples/batch_relay.xl',
                                              'test/classic_logs.xl', 'test/classic_log_errors.xl',
                                              'examples/scale_alerts.xl', 'examples/dispatch_packet.xl',
                                              'test/wire_transfer.xl', 'test/wire_guards.xl',
                                              'test/batch.xl', 'test/batch_errors.xl', 'test/insert_batch.xl',
                                              'examples/parcel_buffer.xl',
                                              'test/buffer.xl', 'test/buffer_errors.xl',
                                              'examples/scan_batch.xl',
                                              'test/extract.xl', 'test/extract_errors.xl', 'examples/handover.xl',
                                              'test/indexed_array.xl', 'test/indexed_array_errors.xl',
                                              'examples/scale_slots.xl',
                                              'test/replace_document.xl', 'test/replace_errors.xl',
                                              'examples/last_manifest.xl',
                                              'test/ascii_integer.xl', 'test/bson_capacity.xl',
                                              'examples/scan_counter.xl',
                                              'test/process_handshake.xl', 'test/handshake_errors.xl',
                                              'examples/scanner_startup.xl',
                                              'test/driver_waits.xl', 'test/driver_wait_errors.xl',
                                              'test/reader_open.xl', 'test/reader_open_errors.xl',
                                              'examples/import_fallback.xl',
                                              'test/cstring_text.xl', 'test/cstring_errors.xl',
                                              'examples/shelf_code.xl',
                                              'test/append_fields.xl', 'test/append_fields_errors.xl',
                                              'examples/inspection_fields.xl',
                                              'test/api_defaults.xl', 'examples/api_profile.xl',
                                              'examples/retry_budget.xl',
                                              'test/socket_timeout.xl', 'test/socket_timeout_errors.xl',
                                              'examples/dispatch_probe.xl',
                                              'test/binary_writers.xl', 'test/binary_rollback.xl',
                                              'examples/label_scan.xl',
                                              'test/nested_writers.xl', 'test/nested_rollback.xl',
                                              'examples/pick_list.xl',
                                              'test/bson_files.xl', 'test/bson_file_errors.xl', 'examples/resume_import.xl',
                                              'examples/dispatch_ready.xl', 'test/topology_policy.xl',
                                              'test/topology_pool.xl', 'test/topology_errors.xl',
                                              'examples/command_latency.xl', 'test/monitor.xl',
                                              'test/cluster_changes.xl', 'test/cluster_change_errors.xl',
                                              'test/cluster_change_pool.xl', 'examples/stock_feed.xl',
                                              'test/client_commands.xl', 'test/client_command_errors.xl',
                                              'test/client_command_session.xl', 'examples/server_probe.xl',
                                              'examples/command_logs.xl', 'test/log_options.xl',
                                              'test/logs.xl', 'test/log_pool.xl',
                                              'test/monitor_pool.xl', 'test/monitor_lifetime.xl',
                                              'examples/stock_audit.xl', 'test/namespace_policy.xl',
                                              'test/namespace_crud.xl', 'test/namespace_lifetime.xl',
                                              'test/namespace_indexes.xl', 'examples/claim_job.xl',
                                              'test/modify_options.xl', 'test/modify.xl',
                                              'test/gridfs_ids.xl', 'test/gridfs_conflicts.xl',
                                              'examples/shipping_labels.xl', 'test/gridfs_transfer.xl',
                                              'test/gridfs_transfer_errors.xl', 'examples/dispatch_archive.xl',
                                              'test/json_reader.xl', 'test/json_errors.xl',
                                              'test/json_files.xl', 'examples/receiving.xl',
                                              'test/collection_bulk.xl', 'test/collection_bulk_errors.xl',
                                              'test/collection_bulk_session.xl', 'examples/reconcile_stock.xl',
                                              'test/write_flags.xl', 'test/write_flag_errors.xl',
                                              'examples/retire_labels.xl', 'test/user_inputs.xl',
                                              'test/isolated_users.xl', 'examples/role_audit.xl',
                                              'test/vectors.xl', 'test/vector_arrays.xl', 'test/vector_errors.xl',
                                              'examples/demand_vector.xl', 'examples/order_balance.xl',
                                              'test/nested_fields.xl', 'test/field_search.xl',
                                              'examples/reprice_order.xl', 'test/overwrite.xl',
                                              'test/overwrite_errors.xl', 'test/session_options.xl',
                                              'test/session_times.xl', 'test/transaction_options.xl',
                                              'examples/checkout_policy.xl', 'test/transaction_retry.xl',
                                              'test/grid_store.xl', 'test/grid_list.xl', 'test/grid_copy.xl',
                                              'test/grid_store_errors.xl', 'test/grid_drop.xl', 'examples/reprint_ticket.xl',
                                              'test/copy_excluding.xl', 'test/copy_lifetime.xl', 'examples/packing_slip.xl',
                                              'test/utf8_values.xl', 'test/utf8_errors.xl', 'examples/shelf_preview.xl',
                                              'test/time_parts.xl', 'test/time_errors.xl', 'examples/handoff_delay.xl',
                                              'test/driver_settings.xl', 'test/driver_errors.xl',
                                              'examples/scanner_health.xl',
                                              'test/server_api.xl', 'test/library_versions.xl',
                                              'test/api_commands.xl', 'examples/stable_health.xl',
                                              'test/validation.xl', 'test/json_options.xl',
                                              'test/field_coercion.xl', 'test/bson_compare.xl', 'examples/scan_labels.xl',
                                              'test/database_visits.xl', 'test/database_visit_errors.xl',
                                              'examples/catalog_budget.xl',
                                              'test/client_databases.xl', 'test/client_database_errors.xl',
                                              'examples/database_inventory.xl',
                                              'test/array_builder.xl', 'test/array_builder_errors.xl', 'examples/pack_orders.xl',
                                              'test/visit.xl', 'test/visit_lifetime.xl', 'examples/inspect_carton.xl',
                                              'test/object_id.xl', 'test/object_id_errors.xl',
                                              'examples/import_window.xl',
                                              'examples/check_import.xl',
                                              'test/uri_options.xl', 'test/uri_lifetime.xl',
                                              'test/uri_errors.xl', 'test/uri_clients.xl',
                                              'examples/warehouse_uri.xl',
                                              'test/cursor_settings.xl', 'test/cursor_reply.xl',
                                              'test/cursor_errors.xl', 'examples/shipment_page.xl',
                                              'test/transaction_callback.xl', 'examples/restock.xl'))
    if args.name == 'imgui':
        # The tiny project-built A/B/C font doubles as a deterministic ImGui input.
        fixture = source.parent / 'freetype/test/fixtures/metrics_fixture.ttf'
        (package / 'test/fixtures').mkdir(exist_ok=True)
        shutil.copy2(fixture.with_name('metadata_cid.otf'), package / 'test/fixtures/metadata_cid.otf')
        shutil.copy2(fixture, package / 'test/fixtures/metrics_fixture.ttf')
        imgui_collection(package / 'test/fixtures')
        manifest['artifact']['xlSources'].append('src/binding.xl')
        manifest['coverage']['tests'].extend(('examples/widgets.xl', 'test/abi.xl',
                                              'test/input.xl', 'test/lifetime.xl', 'test/draw.xl',
                                              'examples/command.xl', 'test/text.xl', 'test/text_lifetime.xl',
                                              'test/text_events.xl', 'test/table.xl', 'test/table_lifetime.xl',
                                              'test/table_input.xl', 'test/text_growth.xl',
                                              'test/text_dynamic.xl', 'examples/work_note.xl',
                                              'test/popup_dismiss.xl',
                                              'test/popup_input.xl', 'test/popup_lifetime.xl',
                                              'examples/confirm_dispatch.xl',
                                              'test/plot_arrays.xl', 'test/plot_sampling.xl',
                                              'test/plot_errors.xl', 'examples/dock_history.xl',
                                              'test/color_input.xl', 'test/color_restore.xl',
                                              'test/color_errors.xl', 'examples/station_colors.xl',
                                              'test/table_sort_rules.xl', 'test/table_sort_input.xl',
                                              'test/table_sort_restore.xl', 'test/table_sort_errors.xl',
                                              'examples/backlog_order.xl',
                                              'test/table_visibility.xl', 'test/table_reorder.xl',
                                              'test/table_visibility_restore.xl', 'test/table_visibility_errors.xl',
                                              'examples/dispatch_columns.xl',
                                              'test/table_cells.xl', 'test/table_cell_input.xl',
                                              'test/table_cell_restore.xl', 'test/table_cell_errors.xl',
                                              'examples/receiving_grid.xl',
                                              'test/text_wrap.xl', 'test/text_wrap_measure.xl',
                                              'test/text_wrap_restore.xl', 'test/text_wrap_errors.xl',
                                              'examples/handling_note.xl',
                                              'test/item_ids.xl', 'test/item_widths.xl',
                                              'test/layout_restore.xl', 'test/item_layout_errors.xl',
                                              'examples/packing_rows.xl',
                                              'test/style_variables.xl', 'test/style_colors.xl',
                                              'test/style_restore.xl', 'test/style_errors.xl',
                                              'examples/cold_storage.xl',
                                              'test/slider_types.xl', 'test/slider_arrays.xl',
                                              'test/slider_angles.xl', 'test/slider_errors.xl',
                                              'examples/light_panel.xl',
                                              'test/drag_types.xl', 'test/drag_arrays.xl',
                                              'test/drag_ranges.xl', 'test/drag_errors.xl',
                                              'examples/weight_window.xl',
                                              'test/vertical_types.xl', 'test/vertical_scale.xl',
                                              'test/vertical_errors.xl', 'examples/dock_load.xl',
                                              'test/component_types.xl', 'test/component_steps.xl',
                                              'test/component_errors.xl', 'examples/carton.xl',
                                              'test/scalar_types.xl', 'test/scalar_steps.xl',
                                              'test/scalar_lifetime.xl', 'examples/recount.xl',
                                              'test/item_input.xl', 'test/disabled_errors.xl',
                                              'examples/release_load.xl',
                                              'test/child_layout.xl', 'test/child_scroll.xl',
                                              'test/child_errors.xl', 'examples/locate_carton.xl',
                                              'test/tab_state.xl', 'test/tab_input.xl',
                                              'test/tab_errors.xl', 'examples/load_pages.xl',
                                              'test/tree_state.xl', 'test/tree_input.xl',
                                              'test/tree_errors.xl', 'examples/shipment_tree.xl',
                                              'test/menu_input.xl', 'test/menu_errors.xl',
                                              'test/shortcuts.xl', 'examples/dispatch_menu.xl',
                                              'test/layout.xl', 'test/layout_errors.xl', 'examples/packing_layout.xl',
                                              'test/clipboard.xl', 'test/clipboard_keys.xl', 'examples/paste_order.xl',
                                              'test/constraints.xl', 'test/constraint_lifetime.xl',
                                              'examples/preview_size.xl', 'test/choices.xl', 'test/choice_input.xl',
                                              'test/choice_lifetime.xl', 'examples/product_picker.xl',
                                              'test/drag_input.xl', 'test/drag_lifetime.xl',
                                              'test/gamepad.xl', 'test/gamepad_errors.xl', 'test/gamepad_focus.xl',
                                              'examples/controller_monitor.xl', 'test/selection.xl',
                                              'test/selection_input.xl', 'test/selection_lifetime.xl',
                                              'examples/shipping_labels.xl', 'test/draw_commands.xl',
                                              'test/draw_bounds.xl', 'examples/label_clip.xl', 'test/fonts.xl',
                                              'examples/lane_pick.xl', 'test/draw_mesh.xl', 'test/mesh_bounds.xl',
                                              'test/draw_textures.xl', 'test/texture_limits.xl',
                                              'examples/packing_proof.xl',
                                              'test/canvas.xl', 'test/canvas_limits.xl', 'examples/loading_bay.xl',
                                              'test/draw_hooks.xl', 'test/draw_hook_errors.xl', 'examples/draw_timeline.xl',
                                              'test/font_lifetime.xl', 'test/font_remove.xl', 'examples/price_fit.xl',
                                              'test/font_stack.xl', 'test/font_stack_errors.xl',
                                              'examples/bin_label.xl', 'examples/zone_sign.xl',
                                              'test/font_faces.xl', 'test/font_faces_errors.xl',
                                              'test/glyph_ranges.xl', 'test/glyph_range_errors.xl',
                                              'examples/aisle_sign.xl',
                                              'test/font_data.xl', 'test/font_data_errors.xl',
                                              'test/font_data_remove.xl', 'examples/zone_font.xl'))
        if args.imgui_desktop:
            manifest['coverage']['tests'].extend(desktop_cases)
        manifest['native']['imgui'] = imgui_stats
    if args.name == 'glad':
        manifest['artifact']['xlSources'].extend(('src/core.xl', 'src/memory.xl'))
        manifest['coverage']['tests'].extend(('examples/triangle.xl', 'test/buffers.xl',
                                              'test/resolver.xl', 'test/memory.xl', 'test/lifetime.xl',
                                              'examples/shelf_map.xl', 'test/owner_thread.xl', 'test/retire.xl',
                                              'examples/renderer_plan.xl', 'test/command_inventory.xl',
                                              'test/texture_read.xl', 'test/texture_limits.xl',
                                              'examples/atlas_preview.xl',
                                              'test/texture_update.xl', 'test/texture_update_errors.xl',
                                              'examples/dock_lights.xl',
                                              'test/upload_rgba.xl', 'test/upload_errors.xl', 'examples/pick_grid.xl',
                                              'test/read_back.xl', 'test/read_back_errors.xl',
                                              'examples/label_preview.xl', 'examples/program_reload.xl',
                                              'test/program_inputs.xl', 'test/program_input_errors.xl',
                                              'examples/material_check.xl',
                                              'test/render_texture.xl', 'test/render_texture_errors.xl',
                                              'test/render_texture_nesting.xl', 'examples/aisle_preview.xl',
                                              'test/texture_region.xl', 'test/texture_region_errors.xl',
                                              'test/texture_region_state.xl', 'examples/inspect_slot.xl',
                                              'test/mapped_bytes.xl', 'test/mapped_errors.xl', 'examples/lane_buffer.xl',
                                              'test/uniform_blocks.xl', 'test/uniform_block_errors.xl',
                                              'examples/status_palette.xl',
                                              'test/compute_state.xl',
                                              'test/program_build.xl', 'test/program_errors.xl'))
        if glad_version == '4.6':
            manifest['coverage']['tests'].extend(('test/compute_program.xl', 'test/compute_errors.xl',
                                                  'examples/tote_totals.xl',
                                                  'examples/compute.xl', 'examples/debug_log.xl', 'test/core4.xl',
                                                  'examples/debug_events.xl', 'examples/frame_budget.xl',
                                                  'test/debug_queue.xl',
                                                  'test/debug_lifetime.xl'))
        if glad_extensions:
            manifest['coverage']['tests'].extend(('examples/texture_quality.xl', 'test/extensions.xl',
                                                  'test/residency.xl'))
        if 'GL_EXT_texture_compression_s3tc' in glad_extensions:
            manifest['coverage']['tests'].extend(('examples/texture_budget.xl', 'examples/driver_features.xl',
                                                   'test/catalog.xl'))
        if glad_profile == 'compatibility':
            manifest['coverage']['tests'].extend(('examples/rack_signal.xl', 'test/compatibility.xl'))
        manifest['native']['glad'] = {'api': f'gl:{glad_profile}={glad_version}',
                                      'extensions': glad_extensions, 'mx': True,
                                      'commands': len(glad_sdk[0]), 'constants': len(glad_sdk[2])}
    if args.name == 'mysql':
        vendor_link = f'native/{args.library[0].name}'
        manifest['links'].append(vendor_link)
        manifest['loadlibs'].append(vendor_link)
        manifest['artifact']['xlSources'].extend(('src/statement.xl', 'src/fields.xl', 'src/rows.xl', 'src/async.xl',
                                                  'src/plugins.xl',
                                                  'src/charset.xl', 'src/attributes.xl', 'src/metrics.xl',
                                                  'src/dynamic.xl', 'src/binlog.xl'))
        manifest['coverage']['tests'].extend(('examples/prepared_query.xl', 'test/prepared.xl',
                                              'test/statement_attributes.xl', 'test/statement_lifetime.xl',
                                              'test/transactions.xl', 'examples/read_pages.xl', 'test/rows.xl',
                                              'test/query_text.xl', 'test/async_query_text.xl',
                                              'examples/carton_plan.xl',
                                              'test/process_list.xl', 'test/process_busy.xl',
                                              'examples/session_visibility.xl',
                                              'examples/shipment_pages.xl', 'test/row_pages.xl', 'test/row_page_groups.xl',
                                              'test/session_changes.xl', 'examples/async_reports.xl',
                                              'test/async.xl', 'test/async_lifetime.xl',
                                              'examples/stream_report.xl', 'test/async_stream.xl',
                                              'examples/async_restock.xl', 'test/async_statement.xl',
                                              'test/async_statement_lifetime.xl', 'test/async_named.xl',
                                              'test/async_named_results.xl', 'examples/async_pick.xl',
                                              'test/bulk.xl', 'test/bulk_errors.xl', 'examples/bulk_stock.xl',
                                              'examples/async_arrivals.xl', 'test/async_bulk.xl',
                                              'test/async_bulk_errors.xl', 'examples/sensor_rows.xl',
                                              'examples/check_import.xl',
                                              'test/catalog.xl', 'test/catalog_errors.xl',
                                              'test/thread_scope.xl', 'test/thread_errors.xl',
                                              'test/plugin_register.xl', 'examples/terminal_plugins.xl',
                                              'test/plugin_info.xl', 'test/plugin_errors.xl',
                                              'test/plugin_load.xl', 'examples/socket_driver.xl',
                                              'test/binlog_file.xl', 'test/binlog_file_errors.xl',
                                              'test/binlog_rotation.xl', 'examples/archive_commits.xl',
                                              'test/binlog_table.xl', 'test/binlog_changes.xl',
                                              'test/binlog_changes_failure.xl', 'examples/shipment_changes.xl',
                                              'test/binlog_idle.xl', 'test/binlog_stream.xl',
                                              'test/binlog_fault.xl', 'examples/watch_commits.xl',
                                              'test/binlog_checksums.xl', 'test/binlog_corruption.xl',
                                              'examples/audit_orders.xl',
                                              'test/binlog_events.xl', 'test/binlog_errors.xl',
                                              'examples/resume_orders.xl',
                                              'test/dynamic_cells.xl', 'test/dynamic_sql.xl',
                                              'examples/restock_card.xl',
                                              'test/local_policy.xl', 'test/async_local_policy.xl',
                                              'examples/intake_gate.xl',
                                              'test/local_chunks.xl', 'test/local_chunk_errors.xl',
                                              'examples/crate_feed.xl',
                                              'test/dynamic_columns.xl', 'test/dynamic_errors.xl',
                                              'test/dynamic_types.xl', 'examples/parcel_labels.xl',
                                              'examples/label_workers.xl',
                                              'test/metrics.xl', 'test/async_metrics.xl',
                                              'examples/driver_profile.xl', 'examples/query_budget.xl',
                                              'test/charsets.xl', 'test/session_info.xl', 'examples/label_payload.xl',
                                              'test/prepared_rows.xl', 'test/prepared_rows_lifetime.xl',
                                              'test/prepared_rows_groups.xl', 'examples/compare_offers.xl',
                                              'test/multi_switch.xl', 'test/async_multi_switch.xl',
                                              'test/connection_attributes.xl', 'test/attribute_errors.xl',
                                              'test/conversion.xl', 'test/conversion_errors.xl',
                                              'test/escape_mode.xl', 'examples/print_label.xl',
                                              'test/attribute_sessions.xl', 'examples/batch_tags.xl',
                                              'test/local_input.xl', 'test/local_input_errors.xl',
                                              'examples/inbound_csv.xl',
                                              'test/async_catalog.xl', 'examples/delivery_columns.xl',
                                              'test/async_pending.xl', 'test/async_pending_groups.xl',
                                              'test/async_pending_close.xl', 'examples/async_warehouse.xl',
                                              'test/async_cancel.xl', 'examples/stock_preview.xl',
                                              'test/pending_query.xl', 'test/pending_groups.xl',
                                              'test/pending_lifetime.xl', 'examples/warehouse_totals.xl',
                                              'test/field_length.xl', 'test/field_bounds.xl',
                                              'examples/pick_ticket.xl',
                                              'test/reconnect.xl', 'test/reconnect_busy.xl',
                                              'examples/shift_change.xl',
                                              'test/tls_options.xl', 'test/tls_connection.xl',
                                              'examples/dock_health.xl',
                                              'test/change_user.xl', 'test/async_change_user.xl',
                                              'examples/counter_handoff.xl',
                                              'test/maintenance.xl', 'test/async_maintenance.xl',
                                              'examples/service_report.xl',
                                              'test/reset_connection.xl', 'test/async_reset_connection.xl',
                                              'examples/dispatch_session.xl',
                                              'test/direct.xl', 'test/direct_groups.xl',
                                              'test/statement_fields.xl', 'examples/freight_quote.xl'))
    if args.name == 'freetype':
        manifest['artifact']['xlSources'].extend(('src/face_types.xl', 'src/constants.xl',
                                                  'src/glyph_images.xl', 'src/outlines.xl', 'src/raster.xl',
                                                  'src/stroker.xl', 'src/bitmap.xl', 'src/color.xl',
                                                  'src/variation.xl', 'src/sfnt.xl', 'src/sfnt_constants.xl',
                                                  'src/cache.xl', 'src/svg.xl', 'src/library.xl',
                                                  'src/metadata.xl', 'src/metadata_constants.xl', 'src/metrics.xl',
                                                  'src/computations.xl', 'src/lcd.xl', 'src/attachment.xl', 'src/incremental.xl',
                                                  'src/sizes.xl', 'src/validation.xl', 'src/compressed_stream.xl', 'src/list.xl',
                                                  'src/native.xl'))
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
                                              'examples/sizes.xl', 'test/sizes.xl',
                                              'examples/synthesis.xl', 'test/validation.xl', 'test/compressed_stream.xl',
                                              'test/list.xl', 'test/modules.xl', 'test/pfr.xl',
                                              'examples/label_spacing.xl', 'examples/font_budget.xl',
                                              'test/error_codes.xl', 'test/error_recovery.xl',
                                              'examples/backup_font.xl',
                                              'test/budget.xl', 'examples/price_label.xl',
                                              'test/driver_properties.xl', 'test/driver_errors.xl',
                                              'examples/label_weight.xl', 'examples/font_slice.xl',
                                              'test/incremental.xl', 'test/incremental_errors.xl',
                                              'examples/receipt_width.xl',
                                              'test/font_stream.xl', 'test/font_stream_errors.xl',
                                              'test/face_predicates.xl', 'test/sbix_pixels.xl',
                                              'test/wws_names.xl', 'examples/glyph_source.xl',
                                              'test/open_options.xl', 'test/open_options_errors.xl',
                                              'examples/font_menu.xl',
                                              'test/font_stream_exceptions.xl',
                                              'test/fallback.xl',
                                              'test/sdf.xl', 'test/sdf_bounds.xl', 'examples/atlas_stroke.xl',
                                              'test/auto_hint.xl', 'test/auto_hint_errors.xl'))
        vendor_link = f'native/{args.library[0].name}'
        manifest['links'].append(vendor_link)
        manifest['loadlibs'].append(vendor_link)
    if args.name == 'webview':
        manifest['native']['creationDiagnostics'] = args.webview_diagnostics
        manifest['coverage']['tests'].extend(('test/status.xl', 'examples/synchronous.xl',
                                              'test/synchronous.xl', 'test/binding_scope.xl',
                                              'test/scoped_status.xl', 'examples/return_count.xl',
                                              'test/callback_errors.xl', 'test/worker.xl',
                                              'examples/startup.xl', 'test/creation.xl',
                                              'examples/expand_label.xl',
                                              'examples/batch_signoff.xl', 'test/close_retry.xl',
                                              'examples/packing_preview.xl', 'test/owner_cleanup.xl',
                                              'examples/stock_balance.xl', 'test/parallel_dispatch.xl',
                                              'examples/stock_report.xl', 'test/worker_close.xl',
                                              'examples/order_preview.xl', 'test/siblings.xl',
                                              'test/sibling_errors.xl', 'examples/shift_handover.xl',
                                              'test/file_url.xl', 'test/file_navigation.xl',
                                              'examples/dispatch_manual.xl',
                                              'examples/pick_list.xl', 'test/reply_values.xl',
                                              'examples/shipping_fee.xl', 'test/json_bridge.xl', 'test/json_handler.xl'))
        if windows:
            manifest['coverage']['tests'].append('test/two_owners.xl')
        else:
            (package / 'test/two_owners.xl').unlink()
    if args.name == 'pdf':
        manifest['artifact']['xlSources'].extend(('src/objects.xl', 'src/containers.xl', 'src/streams.xl',
                                                 'src/writing.xl', 'src/content.xl', 'src/resources.xl', 'src/fonts.xl',
                                                 'src/document_options.xl', 'src/io.xl', 'src/format.xl'))
        manifest['coverage']['tests'].extend(('test/object_graph.xl', 'test/writing.xl', 'test/drawing.xl',
                                             'test/resources.xl', 'test/fonts.xl', 'test/document_options.xl',
                                             'test/metadata_text.xl', 'test/copying.xl', 'test/tokens.xl',
                                             'test/dictionary_visit.xl', 'test/output.xl', 'test/document_io.xl',
                                             'test/format.xl', 'test/format_errors.xl', 'test/checked_reads.xl',
                                             'test/read_limits.xl', 'examples/content_audit.xl',
                                             'test/image_rows.xl', 'test/image_row_errors.xl', 'examples/scan_rows.xl',
                                             'test/image_rgba.xl', 'test/image_rgba_errors.xl',
                                             'examples/stamp_coverage.xl', 'test/indexed.xl',
                                             'test/indexed_errors.xl', 'examples/stock_heatmap.xl',
                                             'test/sample_depths.xl', 'test/sample_errors.xl',
                                             'examples/gray_strip.xl', 'test/decode_samples.xl',
                                             'test/decode_errors.xl', 'examples/negative.xl',
                                             'test/indexed_decode.xl', 'test/indexed_decode_errors.xl',
                                             'examples/bin_capacity.xl', 'test/shared_palette.xl',
                                             'examples/check_marks.xl', 'test/color_key.xl',
                                             'test/color_key_errors.xl',
                                             'test/stencils.xl', 'test/stencil_errors.xl', 'examples/parcel_seals.xl',
                                             'test/palette_filters.xl', 'test/palette_filter_errors.xl',
                                             'examples/load_band.xl',
                                             'test/shared_palette_errors.xl', 'examples/seat_changes.xl'))
        vendor_link = f'native/{args.library[0].name}'
        manifest['links'].append(vendor_link)
        manifest['loadlibs'].append(vendor_link)
    if args.name == 'rabbitmq':
        (package / 'src/wire_constants.xl').write_text(wire_constants, encoding='utf-8', newline='\n')
        catalog = package / 'test/method_catalog.xl.in'
        (package / 'test/method_catalog.xl').write_text(
            catalog.read_text(encoding='utf-8').replace('@CASES@', wire_cases), encoding='utf-8', newline='\n')
        catalog.unlink()
        manifest['native']['framing'] = wire_stats
        manifest['coverage']['tests'].extend(('test/method_catalog.xl', 'test/wire.xl', 'examples/decode_publish.xl',
                                              'test/frames.xl', 'test/frame_errors.xl', 'examples/read_frames.xl',
                                              'examples/protocol_inbox.xl', 'test/protocol_delivery.xl',
                                              'test/protocol_errors.xl', 'test/protocol_envelope.xl',
                                              'test/handshake.xl', 'test/flow.xl',
                                              'test/block_notices.xl', 'examples/pause_orders.xl',
                                              'test/confirmations.xl', 'test/publisher_batch.xl',
                                              'examples/dispatch_batch.xl',
                                              'test/tcp_ownership.xl', 'examples/check_broker.xl',
                                              'examples/message.xl', 'examples/parcel_headers.xl',
                                              'test/table_buffer.xl',
                                              'examples/header_batch.xl', 'test/table_reader.xl',
                                              'test/status.xl', 'test/terminal_failure.xl', 'examples/queue_health.xl',
                                              'test/update_secret.xl', 'examples/renew_worker.xl'))
        manifest['artifact']['xlSources'].extend(('src/fields.xl', 'src/properties.xl', 'src/consumer.xl',
                                                'src/returns.xl', 'src/connection.xl', 'src/uri.xl', 'src/status.xl',
                                                'src/wire_constants.xl', 'src/wire.xl', 'src/frames.xl',
                                                'src/protocol.xl', 'src/confirmations.xl'))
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
            manifest['coverage']['tests'].extend(('examples/tls.xl', 'test/tls.xl', 'test/uri_tls.xl',
                                                  'test/tls_controls.xl', 'examples/tls_preflight.xl'))
    if args.name == 'sciter':
        bundle = package / 'test/fixtures/stock.sar'
        bundle.write_bytes(bytes.fromhex(bundle.with_suffix('.sar.hex').read_text(encoding='ascii')))
        manifest['coverage']['tests'].extend(('examples/dispatch_form.xl', 'test/control_classic.xl',
                                              'test/control_standard.xl'))
        manifest['coverage']['tests'].extend(('examples/shipping_queue.xl', 'test/sort_classic.xl',
                                              'test/sort_standard.xl'))
        manifest['coverage']['tests'].extend(('examples/stock_selection.xl', 'test/envelope_classic.xl',
                                              'test/envelope_standard.xl'))
        manifest['coverage']['tests'].extend(('examples/label_route.xl', 'test/element_asset_classic.xl',
                                              'test/element_asset_standard.xl'))
        manifest['coverage']['tests'].extend(('examples/dock_limits.xl', 'test/assets_classic.xl',
                                              'test/assets_standard.xl'))
        manifest['coverage']['tests'].extend(('examples/stock_labels.xl', 'test/master_css_classic.xl',
                                              'test/master_css_standard.xl'))
        manifest['coverage']['tests'].extend(('examples/scan_counter.xl', 'test/frame_requests.xl',
                                              'test/frame_lifetime.xl'))
        manifest['coverage']['tests'].extend(('examples/checklist.xl', 'test/behavior_classic.xl',
                                              'test/behavior_standard.xl'))
        manifest['coverage']['tests'].extend(('examples/stock_warning.xl', 'test/diagnostics.xl',
                                              'test/diagnostic_limits.xl'))
        manifest['coverage']['tests'].extend(('examples/bin_hint.xl', 'test/popup_classic.xl',
                                              'test/popup_standard.xl'))
        if windows:
            # The native control example calls Win32 directly from xlang.
            manifest['links'].append('user32')
        manifest['coverage']['tests'].extend(('examples/dock_chart.xl', 'test/egl_events.xl'))
        manifest['coverage']['tests'].extend(('examples/capacity_strip.xl', 'test/directx.xl',
                                              'test/directx_errors.xl'))
        manifest['coverage']['tests'].extend(('examples/reorder_tile.xl', 'test/gtk_widget.xl',
                                              'test/gtk_widget_errors.xl'))
        manifest['coverage']['tests'].extend(('examples/dock_panel.xl', 'test/win32_host.xl',
                                              'test/win32_host_errors.xl'))
        manifest['coverage']['tests'].extend(('examples/label_station.xl', 'test/factories.xl',
                                              'test/factory_callbacks.xl'))
        manifest['coverage']['tests'].extend(('examples/scan_queue.xl', 'test/pump_messages.xl',
                                              'test/pump_callback.xl'))
        manifest['coverage']['tests'].extend(('examples/cold_display.xl', 'test/bitmap_texture.xl',
                                              'test/bitmap_texture_errors.xl'))
        manifest['coverage']['tests'].extend(('examples/shelf_lights.xl', 'test/bitmap_region.xl'))
        manifest['coverage']['tests'].extend(('examples/packing_strip.xl', 'test/bitmap.xl',
                                              'test/bitmap_errors.xl'))
        manifest['coverage']['tests'].extend(('examples/scale_display.xl', 'test/child_window.xl'))
        manifest['coverage']['tests'].extend(('examples/parts_link.xl', 'test/links_classic.xl',
                                              'test/links_standard.xl'))
        manifest['coverage']['tests'].extend(('examples/stock_bundle.xl', 'test/archive_classic.xl',
                                              'test/archive_standard.xl'))
        manifest['artifact']['xlSources'].extend(('src/dom.xl', 'src/events.xl', 'src/resources.xl', 'src/graphics.xl',
                                                 'src/bitmap.xl'))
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
                                              'test/event_payloads.xl', 'examples/resource_loader.xl',
                                              'test/resource_handler.xl', 'test/resource_request.xl',
                                              'test/resource_delayed_classic.xl', 'test/resource_delayed_standard.xl',
                                              'examples/stock_chart.xl', 'test/images.xl', 'test/graphics.xl',
                                              'test/paint_lifetime.xl', 'examples/trend_chart.xl',
                                              'test/paths.xl', 'test/gradients.xl',
                                              'examples/shipping_label.xl', 'test/text_layout.xl',
                                              'test/text_lifetime.xl', 'examples/icon_catalog.xl',
                                              'test/graphic_values.xl', 'test/text_values.xl',
                                              'test/canvas_values.xl', 'examples/reorder.xl',
                                              'test/atoms.xl', 'test/variables.xl', 'test/variable_release.xl',
                                              'examples/order_quote.xl', 'test/script_calls.xl',
                                              'test/script_errors.xl', 'test/script_reentry.xl',
                                              'examples/stock_card.xl', 'test/request_boundaries.xl',
                                              'test/arrival_classic.xl', 'test/arrival_standard.xl',
                                              'examples/delivery_quote.xl', 'test/http_boundaries.xl',
                                              'test/http_classic.xl', 'test/http_standard.xl'))
    if args.name == 'libusb':
        manifest['native']['transferBufferAllocator'] = heap if windows else 'libc'
        manifest['artifact']['xlSources'].extend(('src/descriptors.xl', 'src/sync_io.xl', 'src/async_io.xl',
                                                  'src/events.xl', 'src/supplemental_descriptors.xl',
                                                  'src/device_queries.xl', 'src/advanced_io.xl',
                                                  'src/context_options.xl', 'src/logging.xl',
                                                  'src/constants.xl', 'src/control_setup.xl',
                                                  'src/native_transfer.xl', 'src/string_descriptors.xl'))
        manifest['coverage']['tests'].extend(('test/descriptors.xl', 'test/events.xl', 'test/hotplug_host.xl',
                                              'test/event_locks.xl', 'test/supplemental_descriptors.xl',
                                              'test/device_queries.xl', 'test/advanced_io_host.xl',
                                              'test/context_options_host.xl', 'examples/logging.xl',
                                              'examples/shared_default.xl', 'examples/control_setup.xl',
                                              'examples/native_transfer.xl', 'examples/languages.xl',
                                              'test/string_descriptors.xl', 'test/iso_status.xl',
                                              'examples/audio_dropouts.xl'))
        vendor_links = [f'native/{path.name}' for path in args.library]
        manifest['links'].extend(vendor_links)
        manifest['loadlibs'].extend(vendor_links)
    (package / 'xlang.package.json').write_text(json.dumps(manifest, indent=2) + '\n', encoding='utf-8')
    print(json.dumps({'package': str(package), 'runtime_sha256': hashes}, indent=2))


if __name__ == '__main__':
    main()
