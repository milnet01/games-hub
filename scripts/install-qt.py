#!/usr/bin/env python3
"""Install the prebuilt Qt the workflows build against (GHUB-0196).

Usage: install-qt.py <host> <arch>      e.g. linux linux_gcc_64
                                             windows win64_msvc2022_64

Replaces jurplel/install-qt-action. That action was pinned by SHA, but its
action.yml runs `jurplel/install-qt-action/action@v4`, a movable tag, so the
code that installed Qt in the job building the downloads was whatever that
tag pointed at on the day. Everything this script runs is fixed:

- aqtinstall comes from AQT_SRC, a git URL pinned to one commit;
- every other package, the tools that build aqtinstall included, is held
  to one version and the hashes of its files in install-qt-requirements.txt
  and installed with --require-hashes. aqtinstall is then installed with
  --no-deps and --no-build-isolation, so nothing outside that file is
  fetched for it.

Reads QT_VERSION and AQT_SRC from the environment, which each workflow sets
once at the top. Installs to $RUNNER_TEMP/Qt, where ci.yml's cache step
looks, and skips the download when that install is already present.

Then does what the action's environment step did: Qt's bin on PATH, its lib
on LD_LIBRARY_PATH (Linux), and QT_ROOT_DIR / QT_PLUGIN_PATH. CMake finds Qt
through PATH, linuxdeploy-plugin-qt finds qmake there, and release.yml finds
windeployqt there.
"""
import glob
import os
import subprocess
import sys

REQUIREMENTS = os.path.join(os.path.dirname(os.path.abspath(__file__)),
                            'install-qt-requirements.txt')


def run(*cmd):
    print('+', ' '.join(cmd), flush=True)
    subprocess.run(cmd, check=True)


def append_to_file_named_by(var, line):
    """Append `line` to the file whose path is in environment variable `var`.

    Not a change to `var` itself: GITHUB_ENV and GITHUB_PATH each name a file
    the runner reads after the step.
    """
    with open(os.environ[var], 'a', encoding='utf-8') as f:
        f.write(line + '\n')


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    host, arch = sys.argv[1:]
    version = os.environ['QT_VERSION']
    source = os.environ['AQT_SRC']
    tmp = os.environ.get('RUNNER_TEMP') or os.getcwd()
    out = os.path.join(tmp, 'Qt')

    def installs():
        exe = 'qmake.exe' if host == 'windows' else 'qmake'
        return glob.glob(os.path.join(out, version, '*', 'bin', exe))

    if installs():
        print(f'Qt {version} already in {out} -- skipping the download')
    else:
        venv = os.path.join(tmp, 'aqt-venv')
        run(sys.executable, '-m', 'venv', venv)
        bindir = 'Scripts' if os.name == 'nt' else 'bin'
        py = os.path.join(venv, bindir, 'python')
        run(py, '-m', 'pip', 'install', '--quiet', '--require-hashes', '-r', REQUIREMENTS)
        run(py, '-m', 'pip', 'install', '--quiet', '--no-deps', '--no-build-isolation', source)
        run(py, '-m', 'pip', 'check')
        run(py, '-m', 'aqt', 'install-qt', host, 'desktop', version, arch,
            '-m', 'qtmultimedia', '--outputdir', out)

    found = installs()
    if len(found) != 1:
        sys.exit(f'expected one Qt {version} install under {out}, found {found}')
    root = os.path.dirname(os.path.dirname(found[0]))
    print(f'Qt root: {root}')

    # Outside Actions (a local trial run) there is nothing to write to. Both
    # files must exist: appending to one without the other raises KeyError.
    if 'GITHUB_ENV' not in os.environ or 'GITHUB_PATH' not in os.environ:
        return
    append_to_file_named_by('GITHUB_PATH', os.path.join(root, 'bin'))
    append_to_file_named_by('GITHUB_ENV', f'QT_ROOT_DIR={root}')
    append_to_file_named_by('GITHUB_ENV', f'QT_PLUGIN_PATH={os.path.join(root, "plugins")}')
    if host == 'linux':
        lib = os.path.join(root, 'lib')
        old = os.environ.get('LD_LIBRARY_PATH')
        append_to_file_named_by('GITHUB_ENV', f'LD_LIBRARY_PATH={old}:{lib}' if old else f'LD_LIBRARY_PATH={lib}')


if __name__ == '__main__':
    main()
