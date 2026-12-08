#!/usr/bin/env python3
"""scripts/install-qt.py must not fail when only one of the runner's two files
is named in the environment (update-build-49).

It runs the script against a Qt install that is already in place, so nothing
is downloaded, with GITHUB_ENV set and GITHUB_PATH not. The script has to exit
cleanly and write nothing.

Usage: install-qt-test.py [path to install-qt.py]
"""
import os
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
SCRIPT = sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, '..', 'scripts', 'install-qt.py')


def main():
    with tempfile.TemporaryDirectory() as tmp:
        exe = 'qmake.exe' if os.name == 'nt' else 'qmake'
        bindir = os.path.join(tmp, 'Qt', '6.0.0', 'gcc_64', 'bin')
        os.makedirs(bindir)
        open(os.path.join(bindir, exe), 'w').close()
        env_file = os.path.join(tmp, 'github_env')
        env = {k: v for k, v in os.environ.items() if not k.startswith('GITHUB_')}
        env.update(QT_VERSION='6.0.0', AQT_SRC='unused', RUNNER_TEMP=tmp,
                   GITHUB_ENV=env_file)
        host = 'windows' if os.name == 'nt' else 'linux'
        done = subprocess.run([sys.executable, SCRIPT, host, 'x'], env=env,
                              capture_output=True, text=True)
        if done.returncode != 0:
            print('FAIL: exit', done.returncode, '\n', done.stderr.strip().splitlines()[-1])
            return 1
        if os.path.exists(env_file):
            print('FAIL: wrote GITHUB_ENV although GITHUB_PATH was not set')
            return 1
    print('pass: install-qt.py leaves a half-set environment alone')
    return 0


sys.exit(main())
