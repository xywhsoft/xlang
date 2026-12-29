"""Check CppJieba 5.6.7 declarations and the candidate's standalone imports."""

import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import tempfile


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def headers(directory, expected):
    # WindowsPath compares case-insensitively, which reverses MixSegment
    # and MPSegment relative to PosixPath.
    items = sorted(directory.glob('*.hpp'), key=lambda p: p.name)
    data = b''.join(p.name.encode() + b'\0' + p.read_bytes().replace(b'\r\n', b'\n') + b'\0' for p in items)
    if hashlib.sha256(data).hexdigest() != expected:
        raise ValueError(f'Unexpected SDK headers at {directory}')
    return expected


def contracts(*, diagnostics=False, custom=False, views=False):
    """Return C++ expressions and their corresponding xlang operations."""
    operations = {}

    def put(test, target):
        if test in operations:
            raise ValueError(f'Duplicate check for {test}')
        operations[test] = target

    def ctor(cls, args, target):
        put(f'std::is_constructible_v<{cls}, {args}>', target + '.create')

    def method(cls, name, result, args, target, const=True):
        kind = f'{result} ({cls}::*)({args})' + (' const' if const else '')
        put(f'std::is_same_v<decltype(static_cast<{kind}>(&{cls}::{name})), {kind}>', target)

    def function(name, result, args, target):
        kind = f'{result} (*)({args})'
        put(f'std::is_same_v<decltype(static_cast<{kind}>(&cppjieba::{name})), {kind}>', target)

    def field(cls, name, kind, target):
        put(f'std::is_same_v<decltype({cls}::{name}), {kind}>', target)

    text = 'const string&'
    pair = text + ', ' + text
    iterators = 'RuneStrArray::const_iterator, RuneStrArray::const_iterator'
    ranges = iterators + ', vector<WordRange>&'
    shared = 'const DictTrie*, const HMMModel*'
    function('OpenInputFile', 'void', 'ifstream&, ' + text, 'DictionaryInput.create')
    if os.name == 'nt':
        function('Utf8ToWidePath', 'bool', text + ', wstring&', 'windowsPathUnits')
    ctor('Jieba', ', '.join([text] * 5), 'Segmenter')
    ctor('DictTrie', pair + ', DictTrie::UserWordWeightOption', 'Dictionary')
    ctor('HMMModel', text, 'HMMModel')
    ctor('Trie', 'const vector<Unicode>&, const vector<const DictUnit*>&', 'Trie')
    ctor('PreFilter', 'const unordered_set<Rune>&, ' + text, 'PreFilter')
    method('PreFilter', 'HasNext', 'bool', '', 'PreFilter.hasNext')
    method('PreFilter', 'Next', 'PreFilter::Range', '', 'PreFilter.next', False)
    for cls, path_types, pointers in [
        ('MPSegment', pair, 'const DictTrie*'), ('FullSegment', text, 'const DictTrie*'),
        ('HMMSegment', text, 'const HMMModel*'), ('MixSegment', pair + ', ' + text, shared),
        ('QuerySegment', pair + ', ' + text, shared),
    ]:
        ctor(cls, path_types, cls)
        ctor(cls, pointers, cls)
        extra = {'MPSegment': ', size_t', 'MixSegment': ', bool', 'QuerySegment': ', bool'}.get(cls, '')
        if extra:
            method(cls, 'Cut', 'void', text + ', vector<string>&', cls + '.cut')
        for item in ('Word', 'string'):
            method(cls, 'Cut', 'void', f'{text}, vector<{item}>&' + extra, cls + '.cut')
        method(cls, 'Cut', 'void', ranges + extra, cls + '.cutRange')
    method('SegmentBase', 'ResetSeparators', 'bool', text, 'HMMSegment.resetSeparators', False)
    for name, extra, target in [('Cut', ', bool', 'cut'), ('CutForSearch', ', bool', 'cutForSearch'),
                                ('CutHMM', '', 'cutHMM'), ('CutAll', '', 'cutAll'),
                                ('CutSmall', ', size_t', 'cutSmall')]:
        for item in ('Word', 'string'):
            method('Jieba', name, 'void', f'{text}, vector<{item}>&' + extra, 'Segmenter.' + target)
    method('Jieba', 'ResetSeparators', 'void', text, 'Segmenter.resetSeparators', False)
    method('Jieba', 'GetHMMModel', 'const HMMModel*', '', 'Segmenter.copyModel')
    for cls, target in [('Jieba', 'Segmenter'), ('MixSegment', 'MixSegment'), ('MPSegment', 'MPSegment')]:
        method(cls, 'GetDictTrie', 'const DictTrie*', '', target + ('.dictionaryView' if views else '.lookup'))
        method(cls, 'Tag', 'void' if cls == 'Jieba' else 'bool', text + ', vector<pair<string,string>>&',
               target + '.tag')
        if cls != 'MPSegment':
            method(cls, 'LookupTag', 'string', text, target + '.lookupTag')
    if custom:
        method('SegmentBase', 'Cut', 'void', text + ', vector<string>&', 'Dictionary.tagWith')
        method('SegmentTagged', 'Tag', 'bool', text + ', vector<pair<string,string>>&', 'Dictionary.tagWords')
        method('SegmentTagged', 'GetDictTrie', 'const DictTrie*', '', 'Dictionary.lookup')
    method('PosTagger', 'Tag', 'bool', text + ', vector<pair<string,string>>&, const SegmentTagged&',
           'Dictionary.tagWith' if custom else 'MPSegment.tag')
    method('PosTagger', 'LookupTag', 'string', text + ', const SegmentTagged&',
           'Dictionary.lookupTag' if custom else 'MPSegment.lookupTag')
    for cls, target in [('Jieba', 'Segmenter'), ('DictTrie', 'Dictionary')]:
        for args in [pair, text + ', int, ' + text]:
            method(cls, 'InsertUserWord', 'bool', args, target + '.insertUserWord', False)
        method(cls, 'DeleteUserWord', 'bool', pair, target + '.deleteUserWord', False)
        method(cls, 'Find', 'bool', text, target + '.find', False)
        for args, name in [(text, 'loadUserDictionary'), ('const vector<string>&', 'loadUserWords'),
                           ('const set<string>&', 'loadUserSet')]:
            method(cls, 'LoadUserDict', 'void', args, target + '.' + name, False)
    method('DictTrie', 'InserUserDictNode', 'void', text, 'Dictionary.loadUserLine', False)
    method('DictTrie', 'GetMinWeight', 'double', '', 'Dictionary.minimumWeight')
    for cls in ('MPSegment', 'DictTrie'):
        method(cls, 'IsUserDictSingleChineseWord', 'bool', 'const Rune&',
               ('MPSegment' if cls == 'MPSegment' else 'Dictionary') + '.isUserScalar')
    for cls, target in [('Trie', 'Trie'), ('DictTrie', 'Dictionary')]:
        method(cls, 'Find', 'const DictUnit*', iterators, target + '.lookup')
        method(cls, 'Find', 'void', iterators + ', vector<Dag>&, size_t', target + '.graph')
    for name, target in [('InsertNode', 'insert'), ('DeleteNode', 'remove')]:
        method('Trie', name, 'void', 'const Unicode&, const DictUnit*', 'Trie.' + target, False)
    method('HMMModel', 'LoadModel', 'void', text, 'HMMModel.loadModel', False)
    method('HMMModel', 'GetLine', 'bool', 'ifstream&, string&', 'HMMModel.modelLines', False)
    method('HMMModel', 'LoadEmitProb', 'bool', text + ', EmitProbMap&', 'HMMModel.loadEmissions', False)
    method('HMMModel', 'GetEmitProb', 'double', 'const EmitProbMap*, Rune, double', 'HMMModel.emissionProbability')
    for cls, target, count in [('KeywordExtractor', 'KeywordExtractor', 5), ('TextRankExtractor', 'TextRank', 4)]:
        ctor(cls, ', '.join([text] * count), target)
        ctor(cls, shared + ', ' + ', '.join([text] * (count - 3)), target)
        for kind in ['string', 'pair<string,double>', cls + '::Word']:
            args = f'{text}, vector<{kind}>&, size_t'
            if count == 4 and kind.endswith('::Word'):
                args += ', size_t, size_t'
            method(cls, 'Extract', 'void', args, target + '.extract')
        for name, kind, prop in [('word', 'string', 'text'), ('offsets', 'vector<size_t>', 'byteOffsets'),
                                 ('weight', 'double', 'weight')]:
            field(cls + '::Word', name, kind, 'Keyword.' + prop)
    ctor('TextRankExtractor', 'const Jieba&, ' + text, 'TextRank')
    field('Jieba', 'extractor', 'KeywordExtractor', 'Segmenter.extractKeywords')
    for name, kind, prop in [('word', 'string', 'word'), ('begin', 'size_t', 'first'), ('end', 'size_t', 'limit')]:
        field('Jieba::LocWord', name, kind, 'LocWord.' + prop)
    for name in 'BEMS':
        field('HMMModel', 'emitProb' + name, 'EmitProbMap', 'HMMModel.emissions')
    field('HMMModel', 'emitProbVec', 'vector<EmitProbMap*>', 'HMMModel.emissions')
    field('HMMModel', 'statMap', 'char[4]', 'HMMModel.stateLabel')
    field('HMMModel', 'startProb', 'double[4]', 'HMMModel.startProbability')
    field('HMMModel', 'transProb', 'double[4][4]', 'HMMModel.transitionProbability')
    for name, kind, prop in [('word', 'Unicode', 'text'), ('tag', 'string', 'tag'), ('weight', 'double', 'weight')]:
        field('DictUnit', name, kind, 'DictionaryEntry.' + prop)
    for name, kind, prop in [('runestr', 'RuneStr', 'scalar'), ('weight', 'double', 'weight'),
                             ('nexts', 'limonp::LocalVector<pair<size_t,const DictUnit*>>', 'edges'),
                             ('pInfo', 'const DictUnit*', 'selected'), ('nextPos', 'size_t', 'nextPosition')]:
        field('Dag', name, kind, 'DictionaryNode.' + prop)
    for cls, target in [('Word', 'Token'), ('RuneStr', 'Rune')]:
        for name, prop in [('offset', 'byteOffset'), ('unicode_offset', 'runeOffset'), ('unicode_length', 'runeLength')]:
            field(cls, name, 'uint32_t', target + '.' + prop)
    field('Word', 'word', 'string', 'Token.text')
    for cls in ['RuneStr', 'RuneStrLite']:
        field(cls, 'rune', 'uint32_t', 'Rune.scalar')
        field(cls, 'len', 'uint32_t', 'Rune.byteLength')
    for cls, names in [('PreFilter::Range', ('begin', 'end')), ('WordRange', ('left', 'right'))]:
        for name, endpoint in zip(names, ('first', 'limit')):
            field(cls, name, 'RuneStrArray::const_iterator',
                  'PreFilter.next' if cls.startswith('Pre') else 'WordRange.' + endpoint)
    method('WordRange', 'Length', 'size_t', '', 'WordRange.length')
    method('WordRange', 'IsAllAscii', 'bool', '', 'RuneText.isAllAscii')
    function('DecodeUTF8ToRune', 'RuneStrLite', 'const char*, size_t', 'decodeRune')
    function('IsSingleWord', 'bool', text, 'isSingleWord')
    for kind in ['RuneStrArray', 'Unicode']:
        for src in [text, 'const char*, size_t']:
            function('DecodeUTF8RunesInString', 'bool', src + ', ' + kind + '&',
                     'RuneText.create' if src == text else 'decodeRunes')
    function('DecodeUTF8RunesInString', 'Unicode', text, 'RuneText.create')
    for name, result in [('GetWordFromRunes', 'Word'), ('GetStringFromRunes', 'string')]:
        function(name, result, text + ', ' + iterators, 'RuneText.word')
    function('GetWordsFromWordRanges', 'void', text + ', const vector<WordRange>&, vector<Word>&', 'RuneText.words')
    function('GetWordsFromWordRanges', 'vector<Word>', text + ', const vector<WordRange>&', 'RuneText.words')
    function('GetStringsFromWords', 'void', 'const vector<Word>&, vector<string>&', 'stringsFromWords')
    if diagnostics:
        for record, target in [('Word', 'Token'), ('RuneStr', 'Rune'),
                               ('KeywordExtractor::Word', 'Keyword'), ('TextRankExtractor::Word', 'Keyword')]:
            function('operator<<', 'std::ostream&', f'std::ostream&, const {record}&', target + '.debugText')
    return operations


def check_surface(sources, includes, work, *, ranges=True, diagnostics=False, custom=False, views=False):
    table = contracts(diagnostics=diagnostics, custom=custom, views=views)
    if not ranges:
        # Older candidates only produced ranges as part of segmentation.
        old = {'WordRange.first': 'RuneText.word', 'WordRange.limit': 'RuneText.word',
               'WordRange.length': 'Token.runeLength', 'RuneText.words': 'MPSegment.cutRange',
               'stringsFromWords': 'Token.text', 'decodeRunes': 'RuneText.create'}
        table = {test: old.get(target, target) for test, target in table.items()}
    classes = dict(re.findall(r'^export class (\w+)\s*\n(.*?)^end$', sources, re.M | re.S))
    for target in set(table.values()):
        cls, _, name = target.partition('.')
        if name:
            found = re.search(r'^    (?:func |[\w<>?]+ )?' + name + r'(?:\(|$)', classes[cls], re.M)
        else:
            found = re.search(r'^export func ' + cls + r'\(', sources, re.M)
        if not found:
            raise ValueError(f'Missing public xlang target {target}')
    code = ['#include <type_traits>', '#include <cppjieba/Jieba.hpp>', '#include <cppjieba/TextRankExtractor.hpp>',
            'using namespace std;', 'using namespace cppjieba;']
    code.extend(f'static_assert({test});' for test in table)
    if 'xl_jieba_refresh_dictionary' in sources:
        # Extension methods are distinct from the pinned upstream API count.
        code.extend((
            'static_assert(std::is_same_v<decltype(&DictTrie::XlangRefreshDictionary), void (*)(const string&)>);',
            'static_assert(std::is_same_v<decltype(&DictTrie::XlangEvictDictionary), bool (*)(const string&)>);',
        ))
    code.append('int main() {')
    constants = dict(re.findall(r'^export const (?:int|string|c_double) (\w+) = (.+)$', sources, re.M))
    expected = {'WEIGHT_MIN': 'DictTrie::WordWeightMin', 'WEIGHT_MEDIAN': 'DictTrie::WordWeightMedian',
                'WEIGHT_MAX': 'DictTrie::WordWeightMax', 'HMM_BEGIN': 'HMMModel::B', 'HMM_END': 'HMMModel::E',
                'HMM_MIDDLE': 'HMMModel::M', 'HMM_SINGLE': 'HMMModel::S', 'HMM_STATE_COUNT': 'HMMModel::STATUS_SUM'}
    for name in ('MIN_DOUBLE', 'MAX_DOUBLE', 'DICT_COLUMN_NUM', 'UNKNOWN_TAG', 'SPECIAL_SEPARATORS',
                 'POS_M', 'POS_ENG', 'POS_X', 'MAX_WORD_LENGTH'):
        expected[name] = name
    if constants.keys() != expected.keys():
        raise ValueError(f'Unexpected constant set: {sorted(constants.keys() ^ expected.keys())}')
    for number, (name, upstream) in enumerate(expected.items(), 1):
        literal = constants[name]
        if literal.startswith('"'):
            if not isinstance(json.loads(literal), str):
                raise ValueError(name)
            upstream = f'string({upstream})'
        elif not re.fullmatch(r'-?\d+(\.\d+)?(e\d+)?', literal):
            raise ValueError(name)
        code.append(f'if ({upstream} != {literal}) return {number};')
    code.append('}')
    source = work / 'contracts.cpp'
    source.write_text('\n'.join(code) + '\n', encoding='utf8')
    executable = work / ('contracts.exe' if os.name == 'nt' else 'contracts')
    flags = ['-static-libgcc', '-static-libstdc++'] if os.name == 'nt' else []
    for root in includes:
        flags.extend(('-isystem', root))
    subprocess.run(['g++', '-std=c++17', '-Wall', '-Wextra', '-Werror', *flags, source, '-o', executable],
                   timeout=120, check=True)
    result = subprocess.run([executable], timeout=10)
    if result.returncode in range(1, len(expected) + 1):
        raise ValueError('Constant mismatch: ' + list(expected)[result.returncode - 1])
    result.check_returncode()
    return table, constants, digest(source)


def symbols(path):
    cmd = ['objdump', '-p'] if os.name == 'nt' else ['nm', '-D']
    data = subprocess.check_output([*cmd, path], timeout=60).decode('utf8', 'replace')
    return set(re.findall(r'\b(xl_jieba_\w+)\s*$', data, re.M))


def standalone(cli, root, case, timeout):
    # Import checks need the executable only until its symbols have been read.
    with tempfile.TemporaryDirectory(prefix='jieba-program-') as folder:
        program = Path(folder) / ('sample.exe' if os.name == 'nt' else 'sample')
        env = dict(os.environ, XLANG_PACKAGE_PATH=str(root), TEMP=folder, TMP=folder, TMPDIR=folder)
        subprocess.run([cli, 'build', root / 'jieba' / case, '-o', program], cwd=cli.parent,
                       env=env, timeout=timeout, check=True, stdout=subprocess.DEVNULL)
        return {'programSha256': digest(program), 'imports': sorted(symbols(program))}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('cli', 'package-root', 'headers', 'limonp', 'receipt'):
        parser.add_argument('--' + name, type=Path, required=True)
    parser.add_argument('--timeout', type=int, default=240, help='Seconds per standalone xlang build')
    args = parser.parse_args()
    if args.timeout < 1:
        parser.error('--timeout must be positive')
    root = args.package_root.resolve(strict=True)
    cli = args.cli.resolve(strict=True)
    pkg = root / 'jieba'
    sdk = args.headers.resolve(strict=True)
    limonp = args.limonp.resolve(strict=True)
    manifest = pkg / 'xlang.package.json'
    meta = json.loads(manifest.read_bytes())
    sources = '\n'.join((pkg / p).read_text(encoding='utf8') for p in meta['artifact']['xlSources'])
    names = set(re.findall(r'^extern "(xl_jieba_\w+)"', sources, re.M))
    bridge = pkg / 'native' / meta['native']['loadName']
    if digest(bridge) != meta['native']['sha256']:
        raise ValueError('Bridge hash does not match manifest')
    exports = symbols(bridge)
    legacy = {'xl_jieba_cut'}
    if 'xl_jieba_cut_precise_view' in names:
        # Up to 2.4.0 these methods consumed or returned NUL-terminated strings.
        replaced = ('cut_precise cut_all cut_search cut_hmm cut_small tag tag_text lookup_tag extract keyword '
                    'text_rank_extract mp_cut mp_tag mp_lookup full_cut hmm_cut mix_cut mix_tag mix_lookup '
                    'query_cut tfidf_extract').split()
        if 'xl_jieba_trie_insert_view' in names:
            replaced.extend((
                'find insert delete reset_separators tag_name string_data dict_find dict_insert dict_delete '
                'dict_separators dict_cut dict_full dict_tag dict_lookup_tag lookup entry_tag graph '
                'trie_insert trie_delete trie_lookup trie_graph trie_text mp_reset full_reset hmm_reset '
                'mix_reset query_reset'
            ).split())
        legacy.update('xl_jieba_' + name for name in replaced)
        if any('xl_jieba_' + name + '_view' not in names for name in replaced):
            raise ValueError('Missing a counted-text replacement')
    if exports != names | legacy:
        raise ValueError(f'Jieba bridge exports differ: {sorted(exports ^ (names | legacy))}')
    cases = ['examples/cut.xl', *meta['coverage']['tests']]
    # Match the exact parser used by each generation of the package.
    atomic = 'test/word_edits.xl' in cases
    dep_hash = headers(limonp / 'limonp', (
        '3491f343766b69586e1b6d826a68e086cea5a826bdd83af4662117e6dee747d0' if atomic else
        '1645fdb94108032c740c5865a9ecdaa42f062d23a599b813877d0489fd6fe6e4'))
    if atomic:
        sdk_digest = '61d34ad67b62abc213252386d86e93307233166b33aec7a30ee676612e5cb454'
    elif 'test/separators.xl' in cases:
        sdk_digest = 'faa75dcfee12ea2678440f64cb64f6027824b284ebe5452c4623c4104fd24487'
    elif 'test/dictionary_refresh.xl' in cases:
        sdk_digest = 'd4ba3fc15fef83af6d86b9d4b525370c907701ca46b826a448c59bdd1ed579ca'
    elif 'test/trie_prune.xl' in cases:
        sdk_digest = 'ed20d3fc02e783743232810b69d80f58210c3a0269fa7964ce203e5b3db2b768'
    elif 'test/frequency_errors.xl' in cases:
        sdk_digest = '4237c82bbd85947748c906c5ab03cd198977e9e13ff5d7abc61e53681a89c4b8'
    elif 'test/idf_errors.xl' in cases:
        sdk_digest = '160e1ee32cbbd2dfea0143a693af8e8697afd3646423b8cfd8a5042953bfa1d6'
    elif 'test/weight_input.xl' in cases:
        sdk_digest = '211029d9c697a6a101b56c5aac9516cad91c4808b3f2c7f0ce2cf5179df49ef6'
    else:
        sdk_digest = 'd9f16e329219bb3fe40d9a507975dd3f255e54d7cf102ece8eb566397d080831'
    sdk_hash = headers(sdk / 'cppjieba', sdk_digest)
    if len(cases) != len(set(cases)):
        raise ValueError('Duplicate test path')
    imports = {}
    with tempfile.TemporaryDirectory(prefix='jieba-check-') as folder:
        work = Path(folder)
        ranges = 'test/word_ranges.xl' in cases
        if ranges and not {'xl_jieba_words_in_ranges', 'xl_jieba_decode_runes'} <= names:
            raise ValueError('Missing range conversion or byte decoder')
        if 'test/chunk_input.xl' in cases and not {'xl_jieba_input_buffer', 'xl_jieba_input_feed'} <= names:
            raise ValueError('Missing buffered or streaming input bridge')
        if 'test/line_limit.xl' in cases and 'xl_jieba_input_bounded' not in names:
            raise ValueError('Missing bounded line reader')
        if 'test/source_rows.xl' in cases and 'xl_jieba_input_line_number' not in names:
            raise ValueError('Missing input line counter')
        diagnostics = 'test/diagnostics.xl' in cases
        if diagnostics and not {'xl_jieba_debug_word', 'xl_jieba_debug_rune', 'xl_jieba_debug_keyword'} <= names:
            raise ValueError('Missing a diagnostic record formatter')
        views = 'test/retained_dictionary.xl' in cases
        if views:
            references = {'xl_jieba_view_' + name for name in ('segmenter', 'dictionary', 'mp', 'mix', 'trie', 'close')}
            readers = {'xl_jieba_' + name + '_from_view'
                       for name in ('mp', 'full', 'mix', 'query', 'tfidf', 'text_rank')}
            if missing := (references | readers) - names:
                raise ValueError(f'Missing dictionary view declarations: {sorted(missing)}')
        checks, constants, probe = check_surface(
            sources, [sdk, limonp], work, ranges=ranges, diagnostics=diagnostics, custom='test/custom_tags.xl' in cases,
            views=views)
    for case in cases:
        imports[case] = standalone(cli, root, case, args.timeout)
    used = set().union(*(set(info['imports']) for info in imports.values()))
    if names != used:
        raise ValueError(f'Jieba standalone imports differ: {sorted(names ^ used)}')
    report = {'platform': meta['native']['platform'], 'cppjiebaHash': sdk_hash, 'limonpHash': dep_hash,
              'bridgeSha256': digest(bridge), 'manifestSha256': digest(manifest), 'cliSha256': digest(cli),
              'compileProbeSha256': probe, 'contracts': checks, 'constants': constants,
              'legacy': sorted(legacy), 'standalone': imports, 'declarations': sorted(names)}
    args.receipt.write_text(json.dumps(report, indent=2) + '\n', encoding='utf8')
    print(f'{len(checks)} C++ checks, {len(constants)} constants, {len(used)} imports across {len(cases)} cases')


if __name__ == '__main__':
    main()
