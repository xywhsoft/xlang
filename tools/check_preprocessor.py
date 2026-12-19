"""Exercise xlang preprocessing through the installed CLI, DLLs and embedded compiler."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import ctypes
import json
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
WINDOWS = os.name == 'nt'
TARGET = 'win_x64' if WINDOWS else 'linux_x64'
OTHER = 'linux_x64' if WINDOWS else 'win_x64'


def test_host(sdk, compiler):
    dll = ('xlc' if compiler else 'xl')
    api = ctypes.CDLL(str(sdk / (dll + '.dll' if WINDOWS else 'lib' + dll + '.so')))
    def fn(name, result, *params):
        f = getattr(api, dll + name)
        f.restype, f.argtypes = result, params
        return f
    ptr, text, integer = ctypes.c_void_p, ctypes.c_char_p, ctypes.c_int
    create = fn('CreateContext', ptr, ptr)
    destroy = fn('DestroyContext', None, ptr)
    define = fn('SetMacro', integer, ptr, text, text)
    clear = fn('ClearMacros', None, ptr)
    a, b = create(None), create(None)
    assert a and b
    try:
        assert define(a, b'CUSTOM', b'1')
        assert not define(b, b'XL_OS_WINDOWS', b'0')
        def check(ctx, expected):
            source = b'#ifndef CUSTOM\n#define CUSTOM 0\n#end\n#if CUSTOM != %d\n#error "wrong context"\n#end\n' % expected
            if compiler:
                assert fn('AddSourceString', integer, ptr, text, text)(ctx, b'context.xl', source)
                assert fn('Compile', integer, ptr)(ctx)
            else:
                assert fn('RunScriptString', integer, ptr, text)(ctx, source)
        with ThreadPoolExecutor(max_workers=2) as pool:
            one=pool.submit(check,a,1)
            two=pool.submit(check,b,0)
            one.result(timeout=30)
            two.result(timeout=30)
        assert define(a, b'CUSTOM', None)
        check(a, 0)
        assert define(a, b'CUSTOM', b'2')
        clear(a)
        check(a, 0)
    finally:
        destroy(a)
        destroy(b)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--sdk', type=Path, default=ROOT / 'release' / TARGET)
    opts = parser.parse_args()
    sdk = opts.sdk.resolve()
    xl = sdk / ('xl.exe' if WINDOWS else 'xl')
    work = ROOT / 'build' / 'test'
    work.mkdir(parents=True, exist_ok=True)
    calls = 0
    with tempfile.TemporaryDirectory(dir=work, prefix='preprocess-') as tmp:
        d = Path(tmp)
        def put(name, source):
            (d / name).write_text(source, encoding='utf8', newline='\n')
        def cli(*args, ok=True):
            nonlocal calls
            calls += 1
            r = subprocess.run([xl, *args], cwd=d, capture_output=True, timeout=40, encoding='utf8')
            assert r.returncode == (0 if ok else 1), (args,r.returncode,r.stdout,r.stderr)
            return r.stdout, r.stderr
        def run(source, *flags):
            put('case.xl', source)
            return cli('run', 'case.xl', *flags)[0].splitlines()
        assert run('#define a int\na b = 1\nprintln(b)') == ['1']
        assert run('#define 整数 int\n#define 输出 println\n整数 内容 = 12\n输出(内容)') == ['12']
        assert run('#define A B\n#define B C\n#define C int\nA a = 5\nprintln(a)') == ['5']
        assert run('#define A 1\nint AA=3\nprintln(AA)\nprintln("A")\nprintln(A)') == ['3','A','1']
        assert run('#define F(x,y) y\nprintln(F("x,y",1))') == ['1']
        assert run('#define F(x) f"val={x}"\nprintln(F(1))') == ['val=1']
        assert run('#define F(x) ((x)*2)\n#if F(2) == 4\nprintln(2)\n#end') == ['2']
        assert run('#define A 33\nprintln("A")\nprintln(f"A={A}")\n#undef A\nint A=2\nprintln(A)') == ['A','A=33','2']
        assert run('#define ADD(x,y) ((x)+(y))\n#define ALIAS ADD\nprintln(ALIAS(3,4))') == ['7']
        assert run('#if 0\n#define BAD(a) #a\n#else\nprintln(1)\n#end') == ['1']
        assert run('#define SQ(x) ((x)*(x))\n#define SUM(x,y) ((x)+(y))\nprintln(SQ(SUM(1,2)))\nprintln(SQ(SQ(2)))') == ['9','16']
        assert run('#define 空\n#ifdef 空\nprintln(1)\n#end\n#define ZERO 0\n#if ZERO\n#error "bad"\n#elif defined ZERO\nprintln(2)\n#endif') == ['1','2']
        assert run('#if !defined(N) || N\n#error "bad"\n#end\nprintln(N)', '-DN=4','-UN','-DN=0') == ['0']
        assert run('#if (0x10 | 1) == 17 and not false && ((1 << 4) == 2*8) && (1 || 7/0)\nprintln(42)\n#elseif 1/0\n#error "dead"\n#end') == ['42']
        assert run('#if 0\n#if 1/0\n#else\nnot valid !!! (\n#end\n#error "inactive"\n#end\nprintln(__LINE__)\nprintln(__FILE__)') == ['8','case.xl']
        assert run('/* /* abc */\n#if x\n*/\n#define name 7\nprintln("""\n#if 0\nname\n#end\n""")\nprintln(name)')[-1] == '7'
        assert run('#if true\n#doc\ndesc:\n    测试宏。\n#end\nfunc test() as int\nreturn 1\nend\n#end\nprintln(test())') == ['1']
        assert run('auto date = #2026-06-08 03:04:05#\nprintln(1)') == ['1']
        put('public.xl', '#if FLAG\n#define T int\nexport func constant() as T\nreturn 123\nend\n#else\n#error "missing flag"\n#end\n')
        for verb in ('lex','parse','ir','cgen','abi'):
            assert cli(verb,'public.xl','-DFLAG')[0].strip(),verb
        put('warn.xl', '#warning "notice"\nprintln(3)')
        out,err=cli('run','warn.xl')
        assert 'notice' in err and out.strip()=='3'
        warnings = json.loads(cli('check','warn.xl','--json')[0])
        assert warnings['ok'] and 'notice' in warnings['warnings'][0]['message']
        put('imported.xl', '#ifdef LOCAL\n#error "leaked"\n#end\n#define PRIVATE 77\nexport func val() as int\nreturn APP_COUNT\nend')
        put('main.xl', '#define LOCAL\n#if XL_OS_WINDOWS\nimport "./imported.xl" as impl\n#elseif XL_OS_LINUX\nimport "./missing.xl" as impl\n#end\n#ifdef PRIVATE\n#error "leaked"\n#end\nprintln(impl.val())'.replace('XL_OS_WINDOWS','XL_OS_LINUX' if not WINDOWS else 'XL_OS_WINDOWS').replace('#elseif XL_OS_LINUX','#else'))
        project = dict(format='xlang-project-1', kind='exe', entry='main.xl',xlDefines=['APP_COUNT=3'],
                       targetOptions={TARGET:dict(xlDefines=['APP_COUNT=5'],cSources=['active.c']),
                                      OTHER:dict(xlDefines=['APP_COUNT=6'],cSources=['absent.c'])})
        put('active.c','int active(void) { return 2; }\n')
        put('app.xlp', json.dumps(project))
        assert cli('run','app.xlp')[0].strip()=='5'
        assert cli('run','app.xlp','-DAPP_COUNT=9')[0].strip()=='9'
        assert 'missing.xl' in cli('pp','app.xlp','--target',OTHER)[0]
        assert 'APP_COUNT 6' in cli('pp','app.xlp','--target',OTHER,'--dump-macros')[0]
        report = json.loads(cli('check','app.xlp','--json','--source-report')[0])
        assert report['ok'] and 'missing.xl' not in str(report['sourceReport'].get('probes',[]))
        def digest(*flags):
            row=json.loads(cli('check','app.xlp','--json','--source-report',*flags)[0])
            return row['sourceReport']['preprocessSha256']
        assert digest('-DB','-DA=') == digest('-DA=','-DB') != digest('-DA=0','-DB')
        exe = d / ('sample.exe' if WINDOWS else 'sample')
        cli('build','app.xlp','-o',exe,'--input-report','receipt.json')
        receipt = json.loads((d/'receipt.json').read_text(encoding='utf8'))
        assert receipt['preprocessSha256'] == report['sourceReport']['preprocessSha256']
        assert 'absent.c' not in str(receipt) and 'missing.xl' not in str(receipt)
        assert any(f['path'].endswith('active.c') for f in receipt['files'])
        assert subprocess.check_output([exe],cwd=d,timeout=20).strip()==b'5'
        put('imported.xl', '#error "failed import"')
        failure = json.loads(cli('check','app.xlp','--json',ok=False)[0])
        assert failure['phase']=='pp' and 'failed import' in str(failure['diagnostics']),failure
        put('original.xl', '#error "on disk"')
        put('overlay.xl', '#define a int\na b=1\nprintln(b)')
        assert json.loads(cli('check','original.xl','--source-overlay','original.xl','overlay.xl','--json')[0])['ok']
        put('unicode.xl', '#define 类型 int\n类型 b = 1\nprintln(b)\n')
        indexed = json.loads(cli('check','unicode.xl','--semantic-index','--source-report','--json')[0])
        assert indexed['semanticIndex']['nodes'][0]['range']['startColumn']==len('#define 类型 int')+1
        put('pos.xl','\ufeff#define a int\r\na 中文 = missing\r\n')
        diag=json.loads(cli('check','pos.xl','--json',ok=False)[0])['diagnostics'][0]
        assert (diag['line'],diag['column'])==(2,8),diag
        assert json.loads(cli('pp','pos.xl','--json')[0])['expansions'][0]['definitionLine']==1
        for source in ('#else','#end','#define BAD (','#if 1','#if 1\n#else\n#else\n#end',
                       '#define A B\n#define B A\nprintln(A)','#define X 1\n#define X 2',
                       '#define XL_OS_LINUX 1','#if XL_OS_WINDWOS\n#end','#if 1/0\n#end',
                       '#if 9223372036854775807 + 1\n#end','#if 1<<64\n#end',
                       '#define F(x) x\nprintln(F(1,2))','#error "fatal"'):
            put('bad.xl',source)
            result=json.loads(cli('check','bad.xl','--json',ok=False)[0])
            assert not result['ok'] and result['phase']=='pp' and result['diagnostics'],(source,result)
        failure = json.loads(cli('pp','bad.xl','--json',ok=False)[0])
        assert failure['phase']=='pp' and 'fatal' in failure['diagnostics'][0]['message']
        for source in ('#if 1\n'*129+'#end\n'*129,
                       ''.join(f'#define D{i} D{i+1}\n' for i in range(66))+'println(D0)'):
            put('limit.xl',source)
            assert json.loads(cli('check','limit.xl','--json',ok=False)[0])['phase']=='pp'
        put('nested.xl','import xlang\nassert xlang.run("#define a int\\na b = 1\\nprintln(b)\\n")\n')
        assert cli('run','nested.xl')[0].strip()=='1'
        cli('build','nested.xl','-o',exe)
        assert subprocess.check_output([exe],cwd=d,timeout=30).strip()==b'1'
        test_host(sdk, False)
        test_host(sdk, True)
    print(f'PASS {calls} CLI invocations and both embedding contexts on {TARGET}')


if __name__ == '__main__':
    main()
