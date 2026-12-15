# Desktop extension packages

The desktop bindings target Windows x64 and Linux x86-64. The xlang surface
uses C calling conventions. CppJieba, Dear ImGui and webview retain their
upstream C++ implementations behind that boundary.

| Package | Upstream input |
| --- | --- |
| freetype | FreeType 2.15.0-1 from MSYS2 UCRT64 on Windows, 2.14.2+dfsg-1ubuntu0.2 from Ubuntu on Linux |
| glad | GLAD v2.0.8 generated for OpenGL 3.3 core with per-context dispatch. GLFW 3.5.1-1 from MSYS2 UCRT64 on Windows, 3.4-4 from Ubuntu on Linux |
| imgui | Dear ImGui v1.92.5 and Dear Bindings revision `20fd3a9189a7e5e5f40940450667f2e2b5f19c56` |
| jieba | CppJieba v5.6.7 with the five matching UTF-8 resources and limonp v1.0.2 |
| pdf | PDFio v1.6.6 with zlib |
| sciter | [Classic SDK](https://github.com/c-smile/sciter-sdk/tree/f33df075d9eb2f8d252cb88f1b2c8096e56197ed) ABI 9 and [windowed JS SDK 6.0.5.7](https://gitlab.com/sciter-engine/sciter-js-sdk/-/tree/6.0.5.7) ABI 10 |
| webview | webview 0.12.0. It uses WebView2 on Windows and WebKitGTK 4.1 on Linux |
| libusb | libusb 1.0.30-1 from MSYS2 UCRT64 on Windows, 1.0.29-2build1 from Ubuntu on Linux |

The [upstream record](../../dev/release-materials/provenance/desktop-extlibs-upstream-20261203.json)
records the archive, generated source and dictionary hashes used to build
the first delivery.

Use [stage_service_extlib.py](../../tools/stage_service_extlib.py) with a
fresh package root. Pass the SDK header directory and native library via
`--headers` and `--library`, the platform's required notices via `--notice`,
and the pinned backend identity via `--native-version`. Copy the complete
Windows DLL dependency closure with repeated `--dependency`. Use
`--resource` for the FreeType font fixture, Jieba dictionaries and local
Sciter qualification engines. C++ compilation uses `--cxx`.

- For GLAD, generate `gl.c` and its headers from the pinned GLAD tree with
  `python -m glad --reproducible --api gl:core=3.3 --extensions '' --out-path generated c --mx`.
  Supply that file with `--source`, add its include directory and link
  the matched GLFW library.
- For ImGui, run `python dear_bindings.py -o /path/to/imgui/dcimgui /path/to/imgui/imgui.h`.
  Include the directory containing the matching ImGui and generated headers.
  Pass the generated `dcimgui.cpp` and the upstream `imgui.cpp`,
  `imgui_draw.cpp`, `imgui_tables.cpp`, `imgui_widgets.cpp` and `imgui_demo.cpp`
  translation units using `--source`.
- For Jieba, supply the CppJieba and limonp include roots and both notices.
  Add all five dictionary and model resources from the CppJieba tag.
  Run `python tools/prepare_jieba_sdk.py --output /path/to/cppjieba` to verify the
  source archive and apply the two pinned patches. They correct runtime
  dictionary loading, isolated TextRank results and the empty stop-word
  file error path.
- For PDFio 2.6.0 and later, prepare the PDFio v1.6.6 sources with
  `python tools/prepare_pdfio_sdk.py --archive /path/to/pdfio-1.6.6.tar.gz --output /path/to/pdfio-sdk`.
  The tool verifies the archive and applies the document metadata and text encoding patches.
  Configure and build the shared library on Linux. On MinGW
  Windows build the PDFio `pdfio-*.c` units and `ttf.c` with the upstream
  export file `pdfio1.def` and zlib. Compile the `pdfio-*.c` units with
  `-include lib/bindings/pdf/native/pdfio_windows_file.h` and include
  `lib/bindings/pdf/native/pdfio_windows_file.c` for UTF-8 filesystem paths.
- For Sciter, provide one include root with the SDK headers under `legacy/`
  and `standard/`. Pass `sciter_legacy.cpp` and `sciter_standard.cpp` from
  the package's native source directory. Use the GTK 3 header paths from
  `pkg-config --cflags-only-I gtk+-3.0` and `--system-library dl` on Linux.
  Use `--system-library user32` on Windows. The local qualification engines
  use the filenames described in the package README.
- For WebView on Linux, apply the package's `webview-0.12.0-gtk-size.patch`
  from the upstream tree root. It fixes a false error result after sizing
  a GTK window. Build `core/src/webview.cc` with
  C++17, `-shared -fPIC -DWEBVIEW_BUILD_SHARED -Wl,-soname,libwebview.so`,
  the upstream `core/include` directory, and the cflags and libraries from
  `pkg-config --cflags --libs gtk+-3.0 webkit2gtk-4.1`.
  On both platforms, add the matched xlang runtime `include/` directory with
  `--headers` for the native callback ownership declaration.

Validate both fixture programs for each package with
`python tools/check_native_extlib.py NAME --cli <release CLI> --package-root <staging root>`.
Run GLAD, Sciter and WebView on a native display or through `xvfb-run -a` on
Linux. The checker compiles standalone AOT programs and runs them with
only the colocated native package files. It also records the engine,
manifest, program, resource and native library hashes.
