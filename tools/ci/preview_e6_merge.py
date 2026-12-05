#!/usr/bin/env python3
"""Preview the four independent E6 branches without moving refs or the worktree."""
import argparse
import os
import re
import subprocess


def git(*args):
    return subprocess.check_output(['git', *args], text=True).strip()


def preview(base, heads):
    revisions = [base, *heads]
    if len(heads) != 4 or len(set(revisions)) != len(revisions):
        raise ValueError('expected one base and four distinct branch heads')
    for rev in revisions:
        if not re.fullmatch(r'[0-9a-f]{40}', rev) or git('rev-parse', '--verify', rev + '^{commit}') != rev:
            raise ValueError('expected exact commit SHA: ' + rev)
    for head in heads:
        subprocess.run(['git', 'merge-base', '--is-ancestor', base, head], check=True)
    current = base
    env = dict(os.environ, GIT_AUTHOR_NAME='E6 merge preview', GIT_AUTHOR_EMAIL='preview@example.invalid',
               GIT_COMMITTER_NAME='E6 merge preview', GIT_COMMITTER_EMAIL='preview@example.invalid')
    for head in heads:
        # merge-tree returns nonzero on conflicts. Never publish a conflicted tree.
        result = subprocess.run(['git', 'merge-tree', '--write-tree', current, head],
                                check=False, text=True, stdout=subprocess.PIPE)
        if result.returncode != 0:
            raise ValueError('merge preview failed for ' + head + '\n' + result.stdout)
        tree = result.stdout.splitlines()[0]
        if not re.fullmatch(r'[0-9a-f]{40}', tree):
            raise ValueError('unexpected merge-tree output')
        subprocess.run(['git', 'diff', '--check', base, tree], check=True)
        current = subprocess.check_output(['git', 'commit-tree', tree, '-p', current, '-p', head,
                                           '-m', 'E6 preview only'], env=env, text=True).strip()
    return git('rev-parse', current + '^{tree}')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('base')
    parser.add_argument('heads', nargs=4)
    args = parser.parse_args()
    try:
        print(preview(args.base, args.heads))
    except (ValueError, subprocess.CalledProcessError, OSError) as exc:
        parser.exit(1, str(exc) + '\n')


if __name__ == '__main__':
    main()
