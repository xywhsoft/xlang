"""Build or verify a local Windows example ZIP against a merged-suite receipt."""

import argparse
import json
from pathlib import Path
import zipfile

if __package__:
    from . import check_extlib_example_index as index
    from .assemble_extlib_candidates import archive_file, check_names, digest, file_hash
else:
    import check_extlib_example_index as index
    from assemble_extlib_candidates import archive_file, check_names, digest, file_hash


def pick_list():
    return (index.ROOT / 'examples/extlibs/pick_list.xl').read_text(encoding='utf-8').encode('utf-8')


def ticket_search():
    return (index.ROOT / 'examples/extlibs/ticket_search.xl').read_text(encoding='utf-8').encode('utf-8')


def dispatch_card():
    return (index.ROOT / 'examples/extlibs/dispatch_card.xl').read_text(encoding='utf-8').encode('utf-8')


def cross_examples(report):
    files = {'pick_list.xl': pick_list()}
    # Earlier receipts and their ZIPs predate the second cross-package example.
    if 'crossExamplesSha256' in report:
        files['ticket_search.xl'] = ticket_search()
        if 'dispatch_card.xl' in report['crossExamplesSha256']:
            files['dispatch_card.xl'] = dispatch_card()
        index.require(report['crossExamplesSha256'] == {name: digest(data) for name, data in files.items()},
                      'Cross-package example digest mismatch')
    return files


def guide(report):
    rows = index.classify(report)
    packages = report['individualWindowsSuites']['packages']
    index.require('yaml/examples/region.xl' in report['offline'], 'Missing offline starter example')
    extra = cross_examples(report)
    lines = [
        '# xlang 扩展库范例 · Windows x64', '',
        f'本地候选包，含 {len(packages)} 个扩展库、{len(rows)} 个包内范例和 {len(extra)} 个跨库范例。'
        '请在独立目录解压，使用配套的 xlang 工具链。压缩包不含编译器。', '',
        '## 运行第一个范例', '',
        '在解压目录打开新的 PowerShell 窗口。下列命令假设 xl.exe 已加入 PATH。'
        '如果未加入，将 xl.exe 换成本机命令行工具的完整路径。', '',
        '```powershell',
        "$env:XLANG_PACKAGE_PATH = (Resolve-Path './extlibs').Path",
        'xl.exe run ./extlibs/yaml/examples/region.xl',
        '```', '',
        '程序依次输出 `west api`、`west cache` 和 `west mail`。'
        '关闭该 PowerShell 窗口即可结束本次目录设置。', '',
        '## 生成拣货单', '',
        '在同一个窗口运行 `xl.exe run ./pick_list.xl`。'
        '[拣货单源码](pick_list.xl)用 YAML 读取订单，用 LevelDB 保存并重新打开库存，'
        '最后用 PDFio 生成一页拣货单。程序输出 `Pick 13 backorder 3` 和 PDF 的完整路径。'
        '每次运行都新建一个临时目录，保留库存和 PDF 供检查。', '',
    ]
    if 'ticket_search.xl' in extra:
        lines.extend([
            '## 检索工单', '',
            '运行 `xl.exe run ./ticket_search.xl`。[检索源码](ticket_search.xl)用 Jieba 分词，'
            '将 BSON 工单与词条索引一起写入临时 RocksDB 数据库。默认检索“长江大桥”，'
            '找到 0042 和 0044 两张工单。无需启动 MongoDB。', '',
            '将 `$env:XLANG_TICKET_TERM` 设为 `南京市` 后重新运行，结果是 0042 和 0043。'
            '索引仅用于本次演示，程序退出前会清理。', '',
        ])
    if 'dispatch_card.xl' in extra:
        lines.extend([
            '## 打印装车复核卡', '',
            '[复核卡源码](dispatch_card.xl)用 YAML 筛选当前订单，用 BSON 交接货号、闸口和数量。'
            'Sciter 在内存中绘制货位，PDFio 写入复核卡后再读回 24 个货位的颜色。无需数据库服务。', '',
            '```powershell',
            "$env:XLANG_SCITER_ENGINES = (Resolve-Path './extlibs/sciter/resources').Path",
            'xl.exe run ./dispatch_card.xl',
            '```', '',
            '输出 `Dispatch N12 gate 06 loaded 18/24` 和新建的 PDF 文件路径。', '',
        ])
    lines += [
        '## 选择范例', '',
        '每个库的说明列出了运行条件。建议先选离线范例。'
        '涉及数据库、消息队列和桌面窗口的范例可能需要独立服务、测试数据或图形环境。'
        '文件输出应使用新的工作目录，数据库操作应使用隔离的测试实例。'
        '模拟设备和仅验证启动的结果不能证明实体设备可用。', '',
        ' · '.join(f'[{label}](#{name})' for name, label in index.LABELS.items()),
    ]
    for name, label in index.LABELS.items():
        record = packages[name]
        lines.extend(['', f'<a id="{name}"></a>', '', f'## {label}', '',
                      f'版本 {record["version"]}　[使用说明](extlibs/{name}/README.md)'])
        for kind, text in enumerate(index.KINDS):
            links = [f'[{stem}](extlibs/{path})' for path, (lib, stem, group, _) in sorted(rows.items())
                     if lib == name and group == kind]
            if links:
                lines.extend(['', f'**{text}（{len(links)}）**', '', '、'.join(links)])
    return ('\n'.join(lines) + '\n').encode('utf-8')


def validate(name, files, record, expected):
    index.require(files.get('xlang.package.json') == record['manifest'], f'Manifest mismatch for {name}')
    index.require(len(files) == record['treeFiles'] and index.tree_hash(files) == record['treeSha256'],
                  f'Package mismatch for {name}')
    examples = {f'{name}/{path}' for path in files if path.startswith('examples/') and path.endswith('.xl')}
    index.require('README.md' in files and examples == expected, f'Incomplete example index for {name}')


def verify_zip(path, report):
    expected = guide(report)
    rows = index.classify(report)
    packages = report['individualWindowsSuites']['packages']
    with zipfile.ZipFile(path) as archive:
        check_names(archive.namelist())
        files = {name: {} for name in packages}
        index.require('README.md' in archive.namelist() and archive.read('README.md') == expected,
                      'Unexpected example guide')
        extra = cross_examples(report)
        for name, content in extra.items():
            index.require(name in archive.namelist() and archive.read(name) == content,
                          f'Unexpected cross-package example {name}')
        for entry in archive.infolist():
            index.require(entry.external_attr >> 16 == 0o100644, f'Unexpected ZIP attributes for {entry.filename}')
            if entry.filename == 'README.md' or entry.filename in extra:
                continue
            folder, _, relative = entry.filename.partition('/')
            name, _, member = relative.partition('/')
            index.require(folder == 'extlibs' and name in packages and member, f'Unexpected file {entry.filename}')
            files[name][member] = digest(archive.read(entry))
        for name, record in packages.items():
            validate(name, files[name], record, {k for k in rows if k.startswith(name + '/')})
    return file_hash(path)


def build(path, root, report):
    text = guide(report)
    rows = index.classify(report)
    packages = report['individualWindowsSuites']['packages']
    index.require(not path.resolve().is_relative_to(root.resolve()), 'Save the ZIP outside the input tree')
    inputs = {}
    for name, record in packages.items():
        files = index.package_files(root / name)
        validate(name, files, record, {k for k in rows if k.startswith(name + '/')})
        inputs.update({f'{name}/{member}': value for member, value in files.items()})
    check_names(inputs)
    with path.open('xb') as stream:
        try:
            with zipfile.ZipFile(stream, 'w') as archive:
                archive_file(archive, 'README.md', text)
                for name, content in cross_examples(report).items():
                    archive_file(archive, name, content)
                for member, expected in sorted(inputs.items()):
                    data = (root / member).read_bytes()
                    index.require(digest(data) == expected, f'Changed input {member}')
                    archive_file(archive, 'extlibs/' + member, data)
            stream.flush()
            return verify_zip(path, report)
        except BaseException:
            stream.close()
            path.unlink(missing_ok=True)
            raise


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--receipt', type=Path, required=True)
    parser.add_argument('--zip', type=Path, required=True)
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument('--package-root', type=Path, help='Build a new archive from these candidate packages')
    mode.add_argument('--verify', action='store_true', help='Only verify the existing ZIP')
    args = parser.parse_args()
    report = json.loads(args.receipt.read_bytes(), object_pairs_hook=index.unique)
    sha = verify_zip(args.zip, report) if args.verify else build(args.zip, args.package_root, report)
    count = len(cross_examples(report))
    noun = 'example' if count == 1 else 'examples'
    print(f'{report["checkedExamples"]} package examples and {count} cross-package {noun} verified, SHA-256 {sha}')


if __name__ == '__main__':
    main()
