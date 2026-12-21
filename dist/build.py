#!/usr/bin/env python3
#
# build.py              build everything in release.list and zip it
# build.py --release    same, then backup the zip and publish a github release
# build.py --publish    backup and publish the newest zip without building
# build.py --clean      remove output, cache, zips, logs and file lists
# build.py --nobuild    skip packages that compile anything, no zip
# build.py pkg [pkg..]  build only the named packages, no zip (wildcards ok)
#
import fnmatch
import glob
import os
import re
import shutil
import subprocess
import sys
import time
import urllib.request
import zipfile
import zlib
from pathlib import Path

HERE  = Path(__file__).resolve().parent
ROOT  = HERE.parent
OUT   = HERE / "out"
CACHE = HERE / "cache"
TEMP  = CACHE / "tmp"
OLD   = HERE / "old"

PACKAGE_API = ["src", "dst", "copy", "delete", "junk", "rename", "patch", "eol", "make", "run", "github", "url", "log"]


class BuildError(Exception):
    pass


_pkg  = None
_src  = None
_dst  = None
_eol  = []
_logf = None


def log(msg):
    print(msg, flush=True)
    if _logf:
        _logf.write(msg + "\n")


# -------------------------------------------------------------------
# sources
# -------------------------------------------------------------------

# "/x" -> repo root, anything else relative to the package script's folder
def _in(path):
    return ROOT / path[1:] if path.startswith("/") else _pkg / path


def src(path, build=False):
    global _src
    p = _in(path)
    if not p.exists():
        raise BuildError(f"src: {path} does not exist")
    if p.suffix.lower() == ".zip":
        _src = _unzip(p)
    else:
        _src = p
        if build:
            make(path, "clean")
            make(path)
    log(f"  src   {path}")


def github(repo, ref="main", asset=None):
    global _src
    if asset is None:
        # whole repo at branch/tag/commit, always fetched fresh
        url  = f"https://github.com/{repo}/archive/{ref}.zip"
        file = CACHE / "github" / repo / (ref + ".zip")
        _download(url, file)
        to = _unzip(file, repo.replace("/", "_") + "_" + ref)
        _src = next(to.iterdir())
        log(f"  src   github:{repo}@{ref}")
        return
    if ref == "latest":
        url = f"https://github.com/{repo}/releases/latest/download/{asset}"
    else:
        url = f"https://github.com/{repo}/releases/download/{ref}/{asset}"
    file = CACHE / "github" / repo / ref / asset
    if ref == "latest" or not file.exists():
        _download(url, file)
    if file.suffix.lower() == ".zip":
        _src = _unzip(file, repo.replace("/", "_") + "_" + ref + "_" + file.stem)
    else:
        _src = file.parent
    log(f"  src   github:{repo}@{ref}/{asset}")


def url(address):
    global _src
    file = CACHE / "url" / address.split("://", 1)[1]
    _download(address, file)
    if file.suffix.lower() == ".zip":
        _src = _unzip(file, "url_" + file.stem)
    else:
        _src = file.parent
    log(f"  src   {address}")


def _download(url, file):
    log(f"  get   {url}")
    file.parent.mkdir(parents=True, exist_ok=True)
    urllib.request.urlretrieve(url, file)


def _unzip(zpath, name=None):
    to = TEMP / (name or zpath.stem).lower()
    if to.exists():
        shutil.rmtree(to)
    to.mkdir(parents=True)
    with zipfile.ZipFile(zpath) as z:
        for info in z.infolist():
            if info.filename.startswith("__MACOSX/"):
                continue
            target = to / info.filename.lower()
            if info.is_dir():
                target.mkdir(parents=True, exist_ok=True)
                continue
            target.parent.mkdir(parents=True, exist_ok=True)
            with z.open(info) as fi, open(target, "wb") as fo:
                shutil.copyfileobj(fi, fo)
            t = time.mktime(info.date_time + (0, 0, -1))
            os.utime(target, (t, t))
    return to


# -------------------------------------------------------------------
# destination
# -------------------------------------------------------------------

# "c:/x" -> out/drive_c/x, "/x" -> out/x, anything else relative to base
def _out(path, base):
    p = path.lower()
    if len(p) >= 2 and p[1] == ":":
        p = OUT / ("drive_" + p[0]) / p[2:].lstrip("/")
    elif p.startswith("/"):
        p = OUT / p[1:]
    elif base is None:
        raise BuildError("no dst set")
    else:
        p = base / p
    return Path(os.path.normpath(p))


def dst(path):
    global _dst
    _dst = _out(path, OUT)
    _dst.mkdir(parents=True, exist_ok=True)
    log(f"  dst   {_dst.relative_to(OUT)}")


# python 3.8 glob has no case-insensitive option: "a" -> "[aA]"
def _nocase(pattern):
    return "".join(f"[{c.lower()}{c.upper()}]" if c.isalpha() else c for c in pattern)


def copy(pattern, to=None):
    base = ROOT if pattern.startswith("/") else _src
    matches = sorted(glob.glob(str(base) + "/" + _nocase(pattern.lstrip("/"))))
    if not matches:
        raise BuildError(f"copy: nothing matches '{pattern}' in {base}")
    for m in matches:
        m = Path(m)
        if to is None or to.endswith("/") or len(matches) > 1:
            target = _out(to or "", _dst) / m.name.lower()
        else:
            target = _out(to, _dst)
        _copy(m, target)
        log(f"  copy  {m.relative_to(base)} -> {target.relative_to(OUT)}")


def _copy(s, d):
    if s.name == ".DS_Store":
        return
    if s.is_dir():
        d.mkdir(parents=True, exist_ok=True)
        for c in s.iterdir():
            _copy(c, d / c.name.lower())
    else:
        d.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(s, d)


def delete(pattern):
    matches = sorted(glob.glob(str(_out(pattern, _dst))))
    if not matches:
        raise BuildError(f"delete: nothing matches '{pattern}'")
    for m in matches:
        m = Path(m)
        if m.is_dir():
            shutil.rmtree(m)
        else:
            m.unlink()
        log(f"  del   {m.relative_to(OUT)}")


def junk(path="/"):
    root = _out(path, _dst)
    for f in sorted(root.rglob("*"), reverse=True):
        n = f.name.lower()
        if n in (".ds_store", "__macosx", "thumbs.db") or n.startswith("._"):
            if f.is_dir():
                shutil.rmtree(f)
            else:
                f.unlink()
            log(f"  junk  {f.relative_to(OUT)}")


def rename(old, new):
    a = _out(old, _dst)
    b = _out(new, _dst)
    if not a.exists():
        raise BuildError(f"rename: {old} does not exist")
    b.parent.mkdir(parents=True, exist_ok=True)
    a.rename(b)
    log(f"  ren   {a.relative_to(OUT)} -> {b.relative_to(OUT)}")


# lf/cr/mixed -> crlf, files with control bytes are left alone
def eol(pattern, skip=()):
    matches = sorted(glob.glob(str(_out(pattern, _dst)), recursive=True))
    if not matches:
        raise BuildError(f"eol: nothing matches '{pattern}'")
    skip = [_out(s, _dst) for s in skip]
    for m in matches:
        m = Path(m)
        for f in ([m] if m.is_file() else sorted(m.rglob("*"))):
            if not f.is_file():
                continue
            if any(f == s or s in f.parents for s in skip):
                continue
            data = f.read_bytes()
            if not data or any(c < 9 or 13 < c < 32 for c in data):
                continue
            conv = data.replace(b"\r\n", b"\n").replace(b"\r", b"\n").replace(b"\n", b"\r\n")
            if conv != data:
                f.write_bytes(conv)
                _eol.append(str(f.relative_to(OUT)))
                log(f"  eol   {f.relative_to(OUT)}")


# hex bytes, ?? = ignore
def patch(path, find, replace, required=True, desc=""):
    def hexpat(s):
        s = "".join(s.split())
        return [None if s[i:i + 2] == "??" else int(s[i:i + 2], 16) for i in range(0, len(s), 2)]
    a = hexpat(find)
    b = hexpat(replace)
    if len(a) != len(b):
        raise BuildError(f"patch: find and replace differ in length")
    rx = re.compile(b"".join(b"." if x is None else re.escape(bytes([x])) for x in a), re.DOTALL)
    hits = 0
    for m in sorted(glob.glob(str(_out(path, _dst)), recursive=True)):
        m = Path(m)
        for f in ([m] if m.is_file() else sorted(m.rglob("*"))):
            if not f.is_file():
                continue
            data = bytearray(f.read_bytes())
            found = [x.start() for x in rx.finditer(data)]
            for i in found:
                for k, x in enumerate(b):
                    if x is not None:
                        data[i + k] = x
                log(f"  patch {f.relative_to(OUT)} at {i:08x}" + (f" ({desc})" if desc else ""))
            if found:
                f.write_bytes(data)
                hits += len(found)
    if required and not hits:
        raise BuildError(f"patch: pattern not found in {path}")


# -------------------------------------------------------------------
# external tools
# -------------------------------------------------------------------

def make(path, *args):
    run("make", "-C", _in(path), *args)


def run(*args):
    args = [str(a) for a in args]
    p = subprocess.Popen(args, cwd=ROOT, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors="replace")
    for line in p.stdout:
        log(line.rstrip("\n"))
    if p.wait():
        raise subprocess.CalledProcessError(p.returncode, args)


# -------------------------------------------------------------------
# build
# -------------------------------------------------------------------

PKGDIR = HERE / "packages"


# a package is x.py, or a folder x/ holding x.py and its files
def package_file(name):
    f = PKGDIR / (name + ".py")
    return f if f.exists() else PKGDIR / name / (Path(name).name + ".py")


def all_packages():
    names = []
    for f in sorted(PKGDIR.rglob("*.py")):
        name = str(f.relative_to(PKGDIR).with_suffix(""))
        for d in f.parents:
            if d == PKGDIR:
                break
            if (d / (d.name + ".py")).exists():
                name = str(d.relative_to(PKGDIR)) if f == d / (d.name + ".py") else None
                break
        if name:
            names.append(name)
    return names


def find_packages(pattern):
    found = [n for n in all_packages() if fnmatch.fnmatchcase(n, pattern)]
    if not found:
        raise BuildError(f"no packages match '{pattern}'")
    return found


def read_list(file):
    names = []
    for line in file.read_text().splitlines():
        line = line.strip()
        if not line or line.startswith("#"):
            continue
        found = find_packages(line.lstrip("+-").strip())
        names = [n for n in names if n not in found]
        if not line.startswith("-"):
            names += found
    return names


def compiles(name):
    text = package_file(name).read_text()
    return "make(" in text or "build=True" in text


def build_package(name):
    global _pkg, _src, _dst
    file = package_file(name)
    log(f"[{name}]")
    _pkg  = file.parent
    _src  = _pkg
    _dst  = None
    env = {n: globals()[n] for n in PACKAGE_API}
    exec(compile(file.read_text(), str(file), "exec"), env)


def write_eol_list(fname):
    fname.write_text("\n".join(_eol) + "\n")
    log(f"wrote {fname.name}")


def zip_output(zname):
    with zipfile.ZipFile(zname, "w", zipfile.ZIP_DEFLATED) as z:
        for f in sorted(OUT.rglob("*")):
            z.write(f, zname.stem + "/" + str(f.relative_to(OUT)))
    log(f"wrote {zname.name}")


def write_file_list(fname):
    lines = []
    for f in sorted(OUT.rglob("*")):
        lines.append(str(f.relative_to(OUT)) + ("/" if f.is_dir() else ""))
    fname.write_text("\n".join(lines) + "\n")
    log(f"wrote {fname.name}")


def write_changes(fname):
    old = sorted(OLD.glob("raven_*.zip"), key=lambda f: f.stat().st_mtime)
    if not old:
        log(f"no release in {OLD.name}/ to compare with")
        return
    with zipfile.ZipFile(old[-1]) as z:
        before = {i.filename.split("/", 1)[1]: i.CRC for i in z.infolist() if not i.is_dir()}
    now = {str(f.relative_to(OUT)): zlib.crc32(f.read_bytes()) for f in OUT.rglob("*") if f.is_file()}
    lines = [f"compared to {old[-1].name}", ""]
    lines += ["+ " + n for n in sorted(now) if n not in before]
    lines += ["- " + n for n in sorted(before) if n not in now]
    lines += ["* " + n for n in sorted(now) if n in before and now[n] != before[n]]
    fname.write_text("\n".join(lines) + "\n")
    log(f"wrote {fname.name}")


def publish(zname):
    tag = "Raven." + zname.stem.split("_")[1]
    OLD.mkdir(exist_ok=True)
    shutil.copy2(zname, OLD)
    subprocess.run(["gh", "release", "delete", tag, "--cleanup-tag", "-y"], cwd=ROOT)
    run("gh", "release", "create", tag, "--title", tag, "--notes-file", ROOT / "dist" / "release_notes.txt")
    run("gh", "release", "upload", tag, zname, "--clobber")
    log(f"published {zname.name} as {tag}")


def main():
    flags = [a for a in sys.argv[1:] if a.startswith("--")]
    args  = [a for a in sys.argv[1:] if not a.startswith("--")]

    if "--clean" in flags:
        shutil.rmtree(OUT, ignore_errors=True)
        shutil.rmtree(CACHE, ignore_errors=True)
        for f in HERE.glob("raven_*.zip"):
            f.unlink()
        for f in HERE.glob("raven_*.log"):
            f.unlink()
        for f in HERE.glob("files_*.txt"):
            f.unlink()
        return

    if "--publish" in flags:
        publish(sorted(HERE.glob("raven_*.zip"))[-1])
        return

    global _logf
    zname = HERE / time.strftime("raven_%Y%m%d.zip")
    _logf = open(zname.with_suffix(".log"), "w", buffering=1)

    try:
        if args:
            names = []
            for arg in args:
                names += [n for n in find_packages(arg) if n not in names]
        else:
            names = read_list(HERE / "release.list")
    except BuildError as e:
        log(f"error: {e}")
        sys.exit(1)

    if "--nobuild" in flags:
        for name in [n for n in names if compiles(n)]:
            log(f"skip  {name}")
        names = [n for n in names if not compiles(n)]

    if OUT.exists():
        shutil.rmtree(OUT)
    OUT.mkdir()

    for name in names:
        try:
            build_package(name)
        except (BuildError, subprocess.CalledProcessError) as e:
            log(f"\nerror in package '{name}': {e}")
            sys.exit(1)

    write_eol_list(HERE / "files_eol.txt")

    write_file_list(HERE / "files_out.txt")

    if not args and "--nobuild" not in flags:
        write_changes(HERE / "files_changed.txt")
        zip_output(zname)
        if "--release" in flags:
            publish(zname)


main()
