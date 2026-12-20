"""Compare xlang PFR pair results with the exact FreeType SDK in a candidate package."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import runpy
import shutil
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parents[1]
GENERATOR = ROOT / 'lib/bindings/freetype/test/build_pfr_fixture.py'

NATIVE = r'''#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_PFR_H

int main(int argc, char **argv) {
    FT_Library library;
    assert(argc == 3 && !FT_Init_FreeType(&library));
    for (int i = 1; i < argc; ++i) {
        FILE *input = fopen(argv[i], "rb");
        unsigned char data[274];
        assert(input);
        size_t length = fread(data, 1, sizeof(data), input);
        assert(length == (i == 1 ? 267u : 273u));
        assert(!fclose(input));
        for (int memory = 0; memory < 2; ++memory) {
            FT_Face face;
            if (memory)
                assert(!FT_New_Memory_Face(library, data, (FT_Long)length, 0, &face));
            else
                assert(!FT_New_Face(library, argv[i], 0, &face));
            assert(!FT_Set_Pixel_Sizes(face, 16, 32));
            for (unsigned left = 1; left <= 3; ++left) {
                for (unsigned right = 1; right <= 3; ++right) {
                    FT_Vector value = {0};
                    int status = FT_Get_PFR_Kerning(face, left, right, &value);
                    printf("%u %u %d %ld %ld\n", left, right, status, (long)value.x, (long)value.y);
                }
            }
            assert(!FT_Done_Face(face));
        }
    }
    return FT_Done_FreeType(library);
}
'''

XLANG = '''import freetype

func inspect(freetype.Face face)
    try
        face.setPixelSize(32, 16)
        for left in range(1, 4)
            for right in range(1, 4)
                auto status, value = face.pfrKerning(c_uint(left), c_uint(right))
                println(left, right, int(status), int(value.x), int(value.y))
            end
        end
    finally
        face.close()
    end
end

func main(...)
    for path in ["three.pfr", "four.pfr"]
        inspect(freetype.open(path))
        inspect(freetype.openMemory(file.readBytes(path)))
    end
end
'''


def sha(data):
    return hashlib.sha256(data).hexdigest()


def compare(cli, package, compiler, timeout):
    build = runpy.run_path(str(GENERATOR))['build']
    fixtures = {'three.pfr': build(three_pairs=True), 'four.pfr': build()}
    vendor = package / 'native' / ('libfreetype-6.dll' if os.name == 'nt' else 'libfreetype.so.6')
    bridge = package / 'native' / ('xlang_freetype.dll' if os.name == 'nt' else 'libxlang_freetype.so')
    environment = {k: v for k, v in os.environ.items() if not k.upper().startswith('XLANG_')}
    with tempfile.TemporaryDirectory(prefix='pfr-pairs-') as folder:
        work = Path(folder)
        for name, data in fixtures.items():
            (work / name).write_bytes(data)
        source = work / 'probe.xl'
        source.write_text(XLANG, encoding='utf-8', newline='\n')
        (work / 'pairs.c').write_text(NATIVE, encoding='utf-8', newline='\n')
        suffix = '.exe' if os.name == 'nt' else ''
        native = work / ('pairs' + suffix)
        exe = work / ('probe' + suffix)

        def run(args, env):
            result = subprocess.run(args, cwd=work, env=env, capture_output=True, timeout=timeout)
            if result.returncode:
                detail = (result.stdout + result.stderr).decode(errors='replace')[-2000:]
                raise RuntimeError(f'{args[0]} exited with {result.returncode}\n{detail}')
            return result.stdout.decode().splitlines()

        driver = environment.copy()
        search = 'PATH' if os.name == 'nt' else 'LD_LIBRARY_PATH'
        driver[search] = os.pathsep.join(filter(None, (str(vendor.parent), driver.get(search))))
        run([compiler, '-std=c11', '-Wall', '-Wextra', '-Werror', '-isystem', package / 'include',
             'pairs.c', vendor, '-o', native], environment)
        expected = run([native, *fixtures], driver)
        package_env = dict(environment, XLANG_PACKAGE_PATH=str(package.parent))
        run([cli, 'check', source], package_env)
        jit = run([cli, 'run', source], package_env)
        run([cli, 'build', source, '-o', exe], package_env)
        for library in vendor.parent.iterdir():
            shutil.copy2(library, work)
        standalone = environment.copy()
        standalone[search] = str(work)
        aot = run([exe], standalone)
        if not (expected == jit == aot and len(expected) == 36):
            raise ValueError(f'PFR result mismatch\nSDK {expected}\nJIT {jit}\nAOT {aot}')

    # Separate binding parity from the accuracy of the upstream lookup.
    pairs, differences = {}, []
    for index, name in enumerate(fixtures):
        block = expected[index * 18:(index + 1) * 18]
        if block[:9] != block[9:]:
            raise ValueError(f'{name} differs between memory and file faces')
        values = {'AV': -192, 'VA': -128, 'ΔV': 64}
        if index:
            values['AΔ'] = 32
        pairs[name] = {}
        for pos, line in enumerate(block[:9]):
            left, right, status, x, y = map(int, line.split())
            if (left, right) != (1 + pos // 3, 1 + pos % 3) or status or y:
                raise ValueError(f'Unexpected FreeType return for {name} at {pos}: {line}')
            pair = 'AVΔ'[left - 1] + 'AVΔ'[right - 1]
            pairs[name][pair] = x
            if values.get(pair, 0) != x:
                differences.append(dict(fixture=name, pair=pair, encoded=values.get(pair, 0), reported=x))
    return dict(check=True, jit=True, standalone=True, nativeComparisons=len(expected),
                pairedFileAndMemory=True, horizontalAdjustments=pairs, sdkDifferences=differences,
                fixtureSha256={k: sha(v) for k, v in fixtures.items()}, cliSha256=sha(cli.read_bytes()),
                nativeSha256={p.name: sha(p.read_bytes()) for p in (vendor, bridge)},
                generatorSha256=sha(GENERATOR.read_bytes()), probeSha256=sha(Path(__file__).read_bytes()))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--cli', type=Path, required=True)
    parser.add_argument('--package-root', type=Path, required=True)
    parser.add_argument('--receipt', type=Path, required=True)
    parser.add_argument('--compiler', default='gcc')
    parser.add_argument('--timeout', type=int, default=300)
    args = parser.parse_args()
    result = compare(args.cli.resolve(strict=True), args.package_root.resolve(strict=True) / 'freetype',
                     args.compiler, args.timeout)
    args.receipt.write_text(json.dumps(result, indent=2) + '\n', encoding='utf-8')
    print('PFR pairs compared against native FreeType, encoded differences', len(result['sdkDifferences']))
