#!/usr/bin/env python3
"""収録するファイルと C++ の層の境界を検査する（Python 3.11 以上）。"""
from __future__ import annotations

import argparse
from dataclasses import dataclass
import posixpath
from pathlib import Path, PurePosixPath
import re
import subprocess
import sys
import tomllib

FORMATS = set('.arc .bclim .bflim .bcfnt .bclyt .bflyt .bclan .bflan .umsbt .cro .bin .cia .3ds .cxi'.split())
SOURCE = {'.h', '.hpp', '.hh', '.hxx', '.c', '.cc', '.cpp', '.cxx', '.inl', '.ipp'}
LAYERS = {
    'core': set(), 'game': {'core'},
    'ui': {'game', 'core'}, 'world': {'game', 'core'},
    'menu': {'game', 'core'},
    'features': {'ui', 'world', 'menu', 'game', 'core'},
}
RULES = {'game-format', 'generated', 'size', 'personal-path', 'include', 'address', 'concurrency', 'glyph', 'game-value', 'obsolete'}
GLYPHS = 'tools/game_glyphs.txt'  # ゲームの書体に字形があると確かめた字。足すのは tools/game_glyphs.py だけ
OBSOLETE = re.compile(r'\bOBSOLETE_\w+')  # 古い試験の名前の印。どこからも参照させない
PERSONAL = re.compile(
    r'(?i)(?:\b[A-Z]:[\\/]+(?:Users|Documents and Settings)[\\/]+[^\s\\/]+|'
    r'(?<![\w:])/(?:home|Users)/[^\s/]+|/' r'root(?:/|\b))'
)
INCLUDE = re.compile(r'^\s*#\s*include\s*[<"]([^>"\n]+)[>"]', re.MULTILINE)
HEX = re.compile(r"(?<![\w])0[xX]([0-9a-fA-F](?:[0-9a-fA-F']*[0-9a-fA-F])?)(?:[uUlL]*)(?!\w)")
CONCURRENCY = re.compile(r'\bstd\s*::\s*atomic\w*\b|\b__atomic\w*\b|\bvolatile\b')
# コメントと文字列を空白にして、行番号を保ったままコードを調べる。
TOKENS = re.compile(
    r'//[^\n]*|/\*.*?\*/|(?:u8|u|U|L)?R"(?P<delim>[^ ()\\\t\r\n]{0,16})\(.*?\)(?P=delim)"|'
    r'"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])\'', re.DOTALL
)

# 文言の字を調べる時の字句。文字列・文字・コメントを左から順に読む（コメントの中の引用符を文言と取り違えない）。
TEXTS = re.compile(
    r'//[^\n]*|/\*.*?\*/|(?P<raw>(?:u8|u|U|L)?R"(?P<d>[^ ()\\\t\r\n]{0,16})\((?P<body>.*?)\)(?P=d)")|'
    r'"(?P<text>(?:\\.|[^"\\\n])*)"|\'(?P<char>\\[uUx][0-9A-Fa-f]+|\\.|[^\'\\\n])\'', re.DOTALL
)
ESCAPE = re.compile(r'\\u([0-9A-Fa-f]{4})|\\U([0-9A-Fa-f]{8})|((?:\\x[0-9A-Fa-f]{2})+)|\\.', re.DOTALL)

GAME_TYPES = 'src/game/generated/api.hpp'
ALIAS = re.compile(r'\busing\s+(\w+)\s*=\s*(?:\w+::)*(\w+)\s*;')


@dataclass(frozen=True)
class Problem:
    path: str
    line: int
    rule: str
    message: str

    def __str__(self) -> str:
        return f'{self.path}:{self.line}: [{self.rule}] {self.message}'


def normalized(name: str) -> str:
    name = name.replace('\\', '/')
    path = PurePosixPath(name)
    if not name or path.is_absolute() or re.match(r'^[A-Za-z]:', name) or '..' in path.parts:
        raise ValueError('ファイル一覧はリポジトリからの相対パスにしてください')
    return path.as_posix()


def load_allow(data: bytes) -> list[dict]:
    config = tomllib.loads(data.decode('utf-8'))
    if set(config) - {'allow'} or not isinstance(config.get('allow', []), list):
        raise ValueError('許可リストは [[allow]] の配列で指定してください')
    entries = config.get('allow', [])
    for entry in entries:
        if (not isinstance(entry, dict) or set(entry) - {'path', 'rule', 'reason', 'line'}
                or not isinstance(entry.get('rule'), str) or entry['rule'] not in RULES
                or not isinstance(entry.get('reason'), str) or not entry['reason'].strip()
                or not isinstance(entry.get('path'), str)):
            raise ValueError('許可には path・rule・空でない reason が必要です')
        entry['path'] = normalized(entry['path'])
        if any(c in entry['path'] for c in '*?['):
            raise ValueError('許可するパスはファイル名まで指定してください')
        if 'line' in entry and (type(entry['line']) is not int or entry['line'] < 1):
            raise ValueError('line は正の整数にしてください')
    return entries


def layer(path: str) -> str | None:
    parts = PurePosixPath(path).parts
    return parts[1] if len(parts) > 2 and parts[0] == 'src' and parts[1] in LAYERS else None


def target_path(source: str, include: str) -> str:
    include = include.replace('\\', '/')
    if include.startswith('src/'):
        return posixpath.normpath(include)
    if include.split('/')[0] in LAYERS:
        return posixpath.normpath('src/' + include)
    return posixpath.normpath(posixpath.join(posixpath.dirname(source), include))


def unescape(text: str) -> str:
    def one(match: re.Match) -> str:
        if match[1] or match[2]:
            return chr(int(match[1] or match[2], 16))
        if match[3]:
            return bytes.fromhex(match[3].replace('\\x', '')).decode('utf-8', 'ignore')
        return ''
    return ESCAPE.sub(one, text)


def spec_texts(value: object, key: str = '') -> list[str]:
    """spec の文字列。禁則の字の一覧は、描かずに比べるだけなので除く。"""
    if isinstance(value, str):
        return [value]
    if isinstance(value, dict):
        return [s for k, v in value.items() if not str(k).endswith('line_start_forbidden') for s in spec_texts(v, k)]
    if isinstance(value, list):
        return [s for v in value for s in spec_texts(v, key)]
    return []


def game_texts(path: str, text: str) -> list[tuple[int, str]]:
    """ゲームの書体で描き得る文言と行番号: src の文字列と文字、メニューと画面の spec、SD へ出す名前の表。"""
    if path.startswith('src/') and PurePosixPath(path).suffix.lower() in SOURCE:
        found = []
        for match in TEXTS.finditer(text):
            if match['raw'] is not None:
                value = match['body']
            else:
                value = match['text'] if match['text'] is not None else match['char']
                value = unescape(value) if value is not None else None
            if value is not None:
                found.append((text.count('\n', 0, match.start()) + 1, value))
        return found
    if path in ('spec/menu.toml', 'spec/ui.toml'):
        lines = text.splitlines()
        return [(next((n for n, line in enumerate(lines, 1) if s and s.split('\n')[0] in line), 1), s)
                for s in spec_texts(tomllib.loads(text))]
    if path == 'spec/hidden_items.tsv':
        return [(n, line) for n, line in enumerate(text.splitlines(), 1) if not line.startswith('#')]
    return []


def load_game_types(data: bytes) -> frozenset[str]:
    return frozenset(re.findall(r'^struct (\w+)\s*\{?$', data.decode('utf-8'), re.MULTILINE))


def unaligned_values(code: str, types: frozenset[str]) -> list[tuple[int, str]]:
    """ゲームの型を、境界を書かずに値で持つ宣言。ゲームの型はすき間なしで定義してあり、置き場所が 4 の倍数にならないことがある。"""
    names = set(types) | {m[1] for m in ALIAS.finditer(code) if m[2] in types}
    found = []
    for match in re.finditer(r'(?:^|[;{}(])[ \t]*((?:(?:static|const|constexpr|inline|mutable|alignas\(\d+\))\s+)*)(?:\w+::)*(\w+)\s+(\w+)\s*(?:\[[^\]\n]*\]\s*)*[;{=,]',
                             code, re.MULTILINE):
        if match[2] in names and 'alignas' not in match[1] and match[3] not in ('final',):
            found.append((code.count('\n', 0, match.start(2)) + 1, match[2]))
    return found


def load_glyphs(data: bytes) -> frozenset[str]:
    lines = data.decode('utf-8').splitlines()
    return frozenset(''.join(line for line in lines if not line.startswith('# ')))


def scan(path: str, data: bytes, allow: list[dict] = (), glyphs: frozenset[str] | None = None,
         types: frozenset[str] = frozenset()) -> list[Problem]:
    path = normalized(path)
    problems = []

    def add(rule: str, message: str, line: int = 1) -> None:
        if not any(e['path'] == path and e['rule'] == rule
                   and ('line' not in e or e['line'] == line) for e in allow):
            problems.append(Problem(path, line, rule, message))

    p = PurePosixPath(path)
    if p.suffix.lower() in FORMATS:
        add('game-format', 'ゲーム由来の形式は収録できません')
    if p.parts[0].lower() in {'build', 'out'} or path.lower() == 'gohan.local.toml':
        add('generated', 'ローカル設定・生成物は収録できません')
    if len(data) > 1_000_000:
        add('size', 'ファイルが 1 MB（1,000,000 bytes）を超えています')
    try:
        text = data.decode('utf-8-sig')
    except UnicodeDecodeError:
        return problems
    if '\0' in text:
        return problems
    for n, line in enumerate(text.splitlines(), 1):
        if PERSONAL.search(line):
            add('personal-path', '個人の環境を指す絶対パスがあります', n)
        for name in OBSOLETE.findall(line):
            if name != p.stem:
                add('obsolete', f'古い試験 {name} を参照しています', n)
    if p.name.startswith('OBSOLETE_') and not text.startswith(('#error ', 'raise SystemExit(')):
        add('obsolete', '古い試験は、先頭で必ず止まるようにしてください（C++ は #error、Python は raise SystemExit）')
    if glyphs is not None:
        for n, value in game_texts(path, text):
            missing = ''.join(sorted({c for c in value if ord(c) > 0x7E and c not in glyphs}))
            if missing:
                add('glyph', f'ゲームの書体にあると確かめていない字: {missing}（python tools/game_glyphs.py で確かめる。無い字は言い換える）', n)
    if not path.startswith('src/') or p.suffix.lower() not in SOURCE:
        return problems
    code = TOKENS.sub(lambda m: re.sub(r'[^\n]', ' ', m.group()), text)
    source_layer = layer(path)
    # include の文字列を残し、コメント内に書いた見本は対象にしない。
    for match in INCLUDE.finditer(text):
        hash_offset = text.find('#', match.start(), match.end())
        if code[hash_offset:hash_offset + 1] != '#':
            continue
        target = target_path(path, match[1])
        dest_layer = layer(target)
        if source_layer and dest_layer:
            allowed = dest_layer == source_layer or dest_layer in LAYERS[source_layer]
            if source_layer == dest_layer == 'features':
                allowed = p.parts[2] == PurePosixPath(target).parts[2]
            if not allowed:
                add('include', f'層の依存方向に反します: {match[1]}', text.count('\n', 0, hash_offset) + 1)
    if source_layer != 'game':
        for match in HEX.finditer(code):
            if 0x00100000 <= int(match[1].replace("'", ''), 16) <= 0x3FFFFFFF:
                add('address', '番地らしい数値は src/game に集めてください', code.count('\n', 0, match.start()) + 1)
    if types and path != GAME_TYPES:
        for n, name in unaligned_values(code, types):
            add('game-value', f'ゲームの型 {name} を値で持つ時は alignas(8) を付けてください（ゲームの命令は揃っていない番地で落ちる）', n)
    if source_layer != 'core':
        for match in CONCURRENCY.finditer(code):
            add('concurrency', 'スレッド間の受け渡しは core の部品を使ってください', code.count('\n', 0, match.start()) + 1)
    return problems


def git_bytes(root: Path, *args: str) -> bytes:
    result = subprocess.run(['git', *args], cwd=root, capture_output=True, check=False)
    if result.returncode:
        raise ValueError(result.stderr.decode('utf-8', 'replace').strip())
    return result.stdout


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument('--all', action='store_true', help='追跡中の全ファイル')
    mode.add_argument('--staged', action='store_true', help='コミット予定の内容（インデックス）')
    parser.add_argument('--root', type=Path, default=Path(__file__).resolve().parents[1])
    parser.add_argument('--files-from', type=Path, help='UTF-8 の相対パス一覧（改行または NUL 区切り）')
    parser.add_argument('files', nargs='*', help='明示的な相対パス。指定時は git を呼ばず手元の内容を検査')
    args = parser.parse_args(argv)
    root = args.root.resolve()
    try:
        explicit = args.files_from is not None or bool(args.files)
        if explicit:
            names = list(args.files)
            if args.files_from is not None:
                listing = args.files_from.read_text(encoding='utf-8-sig')
                names += listing.split('\0') if '\0' in listing else listing.splitlines()
        elif args.staged:
            names = git_bytes(root, 'diff', '--cached', '--name-only', '--diff-filter=ACMR', '-z').decode('utf-8').split('\0')
        else:
            names = git_bytes(root, 'ls-files', '-z').decode('utf-8').split('\0')
        names = sorted({normalized(n) for n in names if n})

        def read(name: str) -> bytes:
            if args.staged and not explicit:
                return git_bytes(root, 'show', ':' + name)
            file = (root / name).resolve()
            if not file.is_relative_to(root):
                raise ValueError('リポジトリの外を指すファイルは読めません')
            return file.read_bytes()

        allow_name = 'tools/check_allow.toml'
        if args.staged and not explicit:
            tracked = git_bytes(root, 'ls-files', '-z', '--', allow_name).decode('utf-8').split('\0')
            allow = load_allow(read(allow_name)) if allow_name in tracked else []
        else:
            allow = load_allow(read(allow_name)) if (root / allow_name).exists() else []
        def present(name: str) -> bool:
            if args.staged and not explicit:
                return name in git_bytes(root, 'ls-files', '-z', '--', name).decode('utf-8').split('\0')
            return (root / name).exists()

        glyphs = load_glyphs(read(GLYPHS)) if present(GLYPHS) else None
        types = load_game_types(read(GAME_TYPES)) if present(GAME_TYPES) else frozenset()
        problems = [problem for name in names for problem in scan(name, read(name), allow, glyphs, types)]
    except (OSError, ValueError) as error:
        print(f'check: エラー: {error}', file=sys.stderr)
        return 2
    for problem in problems:
        print(problem)
    print(f'check: {len(names)} ファイル、問題 {len(problems)} 件')
    return 1 if problems else 0


if __name__ == '__main__':
    sys.exit(main())
