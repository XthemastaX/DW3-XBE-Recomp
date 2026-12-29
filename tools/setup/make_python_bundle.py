r"""A private Python for the release's setup, copied from this machine's install (the version the tools are tested
with): <out>\python.exe + its DLLs, the standard library (no tests, IDLE or pip; Tk stays for the setup window), and only the packages the setup's
tools import, with their license files:
  numpy, scipy (BSD), Pillow (MIT-CMU), opencv-python-headless (Apache 2.0; its FFmpeg is LGPL), capstone (BSD).
Testers need nothing installed. Setup.bat runs  python\python.exe -s -E tools\setup\setup.py ...  (-s -E: no user
site-packages, no PYTHON* variables from the tester's own Python).

    py -3 make_python_bundle.py <out folder>"""
import importlib.metadata as md
import os
import shutil
import sys

PACKAGES = ['numpy', 'scipy', 'pillow', 'opencv-python-headless', 'capstone']
SKIP_LIB = {'test', 'idlelib', 'turtledemo', 'ensurepip', 'site-packages', '__pycache__', 'lib2to3',
            'pydoc_data'}
SKIP_DLLS = ()   # tkinter stays: the setup window (setup_gui.py)


def copytree(src, dst, skip=()):
    shutil.copytree(src, dst, dirs_exist_ok=True,
                    ignore=lambda d, names: [n for n in names if n in skip or n == '__pycache__' or n.endswith('.pyc')])


def main(out):
    prefix = sys.base_prefix
    if os.path.exists(out):
        shutil.rmtree(out)
    os.makedirs(out)
    for f in os.listdir(prefix):
        p = os.path.join(prefix, f)
        if os.path.isfile(p) and (f.endswith('.dll') or f in ('python.exe', 'pythonw.exe', 'LICENSE.txt')):
            shutil.copy2(p, out)
    os.makedirs(os.path.join(out, 'DLLs'))
    for f in os.listdir(os.path.join(prefix, 'DLLs')):
        if not f.lower().startswith(SKIP_DLLS):
            shutil.copy2(os.path.join(prefix, 'DLLs', f), os.path.join(out, 'DLLs'))
    copytree(os.path.join(prefix, 'Lib'), os.path.join(out, 'Lib'), SKIP_LIB)
    site = os.path.join(out, 'Lib', 'site-packages')
    os.makedirs(site)
    for name in PACKAGES:
        dist = md.distribution(name)
        files = [f for f in dist.files if not f.parts or f.parts[0] not in ('..',)]
        base = dist.locate_file('')
        tops = {f.parts[0] for f in files}
        for t in sorted(tops):
            src = os.path.join(base, t)
            if os.path.isdir(src):   # their test suites go (numpy.testing stays: numpy imports it)
                copytree(src, os.path.join(site, t), ('tests',) if name in ('numpy', 'scipy') else ())
            elif os.path.isfile(src) and not t.endswith('.whl'):
                shutil.copy2(src, site)
        print(f'{name} {dist.version}: {", ".join(sorted(tops))}')
    size = sum(os.path.getsize(os.path.join(d, f)) for d, _, fs in os.walk(out) for f in fs)
    print(f'{out}: {size / 2 ** 20:.0f} MB')


if __name__ == '__main__':
    main(sys.argv[1])
