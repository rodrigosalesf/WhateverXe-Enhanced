#!/usr/bin/env python3
"""Preview four E6 branches in a trusted checkout without moving refs or worktree."""
import argparse
from pathlib import Path
import re
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from checked_exec import SubprocessError, git_preview


def preview(base, heads):
    revisions = [base, *heads]
    if len(heads) != 4 or len(set(revisions)) != len(revisions):
        raise ValueError('expected one base and four distinct branch heads')
    for rev in revisions:
        if not re.fullmatch(r'[0-9a-f]{40}', rev) or git_preview('commit', rev).stdout.decode().strip() != rev:
            raise ValueError('expected exact commit SHA: ' + rev)
    for head in heads:
        git_preview('ancestor', base, head)
    current = base
    for head in heads:
        # Never publish a conflicted tree. Git may create temporary objects.
        result = git_preview('merge', current, head)
        if result.returncode != 0:
            raise ValueError('merge preview failed for ' + head + '\n' + result.stdout.decode(errors='replace'))
        tree = result.stdout.decode().splitlines()[0]
        if not re.fullmatch(r'[0-9a-f]{40}', tree):
            raise ValueError('unexpected merge-tree output')
        git_preview('diff', base, tree)
        current = git_preview('preview-commit', tree, current, head).stdout.decode().strip()
        if not re.fullmatch(r'[0-9a-f]{40}', current):
            raise ValueError('unexpected preview commit')
    return git_preview('tree', current).stdout.decode().strip()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('base')
    parser.add_argument('heads', nargs=4)
    args = parser.parse_args()
    try:
        print(preview(args.base, args.heads))
    except (ValueError, SubprocessError, OSError) as exc:
        parser.exit(1, str(exc) + '\n')


if __name__ == '__main__':
    main()
