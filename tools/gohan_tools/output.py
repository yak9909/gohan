"""作業ツリー間で共有する配布先を決める。"""
import os
from pathlib import Path


def primary(root: Path) -> Path:
    """通常の作業ツリーはそのまま、リンクした作業ツリーは登録元を返す。"""
    root = root.resolve()
    link = root / '.git'
    if not link.is_file():
        return root
    line = link.read_text(encoding='utf-8').strip()
    if not line.startswith('gitdir: '):
        raise ValueError('作業ツリーの登録先を確認できません')
    admin = (root / line.removeprefix('gitdir: ')).resolve()
    common = admin / 'commondir'
    if not common.is_file():  # サブモジュールなど
        return root
    gitdir = (admin / common.read_text(encoding='utf-8').strip()).resolve()
    if gitdir.name != '.git':  # ベアリポジトリには本体がない
        return root
    backlink = (admin / (admin / 'gitdir').read_text(encoding='utf-8').strip()).resolve()
    if admin.parent != gitdir / 'worktrees' or backlink != link or not (gitdir.parent / 'Makefile').is_file():
        raise ValueError('作業ツリーと本体の対応を確認できません')
    return gitdir.parent


if __name__ == '__main__':
    # MSYS make のターゲットにドライブ文字を含めない。
    print(Path(os.path.relpath(primary(Path.cwd()) / 'out')).as_posix())
