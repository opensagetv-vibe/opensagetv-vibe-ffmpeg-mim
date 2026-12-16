"""Project-owned external storage. Safe to copy with a fixed PROJECT_NAME.

This module has no shared-tool dependency. Missing folders are recreated, not
their missing contents. It never downloads, creates keys, or deletes files.
"""
import argparse
import json
import os
from pathlib import Path
import stat

PROJECT_NAME = 'opensagetv-vibe-ffmpeg-mim'
REPO = Path(__file__).resolve().parent


def data_root():
    explicit = os.environ.get('SAGETV_DATA_ROOT')
    if explicit:
        root = Path(explicit)
        if not root.is_absolute():
            raise ValueError('SAGETV_DATA_ROOT must be absolute')
        return root
    # Native: ROOT/projects/name -> ROOT/workspace. Reusable DEV aliases:
    # /workspace/alias or /project -> /workspace (data bind, not source).
    return REPO.parent.parent / 'workspace'


def checked(path):
    path = Path(os.path.abspath(path))
    for entry in (path, *path.parents):
        if entry.exists() or entry.is_symlink():
            value = entry.lstat()
            if stat.S_ISLNK(value.st_mode) or getattr(value, 'st_file_attributes', 0) & 0x400:
                raise ValueError('Refusing linked storage path: ' + str(entry))
    return path


def ensure():
    root = checked(data_root())
    values = {kind: checked(root / PROJECT_NAME / kind)
              for kind in ('tmp', 'output', 'persistent')}
    for path in values.values():
        path.mkdir(parents=True, exist_ok=True)
    # These are shared naming conventions, not a shared setup dependency.
    for name in ('_deleteme', '_EMAIL'):
        checked(root / name).mkdir(parents=True, exist_ok=True)
    return values


def path(kind, *parts):
    if kind not in ('tmp', 'output', 'persistent'):
        raise ValueError('Expected tmp, output or persistent')
    suffix = Path(*parts)
    if suffix.is_absolute() or '..' in suffix.parts:
        raise ValueError('Storage suffix must stay inside its category')
    return checked(ensure()[kind] / suffix)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--path', choices=('tmp', 'output', 'persistent'))
    args = parser.parse_args()
    values = ensure()
    if args.path:
        print(values[args.path])
    else:
        print(json.dumps({key: str(value) for key, value in values.items()}, indent=2))


if __name__ == '__main__':
    main()
