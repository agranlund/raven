#!/usr/bin/env python3
#
# build.py              build everything in release.list and zip it
# build.py --release    same, then backup the zip and publish a github release
# build.py --publish    backup and publish the newest zip without building
# build.py --clean      remove output, cache, zips, logs and file lists
# build.py --nobuild    skip packages that compile anything, no zip
# build.py --image      only make the disk image from the current out/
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
import urllib.error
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

PACKAGE_API = ["src", "dst", "copy", "delete", "junk", "rename", "patch", "prgflags", "eol", "make", "run", "github", "url", "log"]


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


JUNK = (".ds_store", "__macosx", "thumbs.db", ".fseventsd", ".spotlight-v100", ".trashes", ".temporaryitems")


def _isjunk(name):
    n = name.lower()
    return n in JUNK or n.startswith("._")


# -------------------------------------------------------------------
# sources
# -------------------------------------------------------------------

# "c:/x" -> out/drive_c/x, "/x" -> repo root, anything else relative to the package script's folder
def _in(path):
    if len(path) >= 2 and path[1] == ":":
        return _out(path, None)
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
        # whole repo at branch/tag/commit, cached per commit
        sha  = _github_sha(repo, ref)
        file = CACHE / "github" / repo / (sha + ".zip")
        if not file.exists():
            for old in file.parent.glob("*.zip*"):
                if re.fullmatch(r"[0-9a-f]{40}\.zip(\.etag|\.part)?", old.name):
                    old.unlink()
            _download(f"https://github.com/{repo}/archive/{sha}.zip", file)
        to = _unzip(file, repo.replace("/", "_") + "_" + sha[:12])
        _src = next(to.iterdir())
        log(f"  src   github:{repo}@{ref} {sha[:12]}")
        return
    if ref == "latest":
        url = f"https://github.com/{repo}/releases/latest/download/{asset}"
    else:
        url = f"https://github.com/{repo}/releases/download/{ref}/{asset}"
    file = CACHE / "github" / repo / ref / asset
    _download(url, file)
    if file.suffix.lower() == ".zip":
        _src = _unzip(file, repo.replace("/", "_") + "_" + ref + "_" + file.stem)
    else:
        _src = file.parent
    log(f"  src   github:{repo}@{ref}/{asset}")


# one small git request, not the rate limited github api
def _github_sha(repo, ref):
    if re.fullmatch(r"[0-9a-f]{40}", ref):
        return ref
    p = subprocess.run(["git", "ls-remote", f"https://github.com/{repo}", ref], capture_output=True, text=True)
    if p.returncode:
        raise BuildError(f"github: ls-remote {repo} failed: {p.stderr.strip()}")
    refs = dict(reversed(line.split("\t")) for line in p.stdout.splitlines())
    for name in (f"refs/heads/{ref}", f"refs/tags/{ref}^{{}}", f"refs/tags/{ref}"):
        if name in refs:
            return refs[name]
    raise BuildError(f"github: {repo} has no branch or tag '{ref}'")


def url(address):
    global _src
    file = CACHE / "url" / address.split("://", 1)[1]
    _download(address, file)
    if file.suffix.lower() == ".zip":
        _src = _unzip(file, "url_" + file.stem)
    else:
        _src = file.parent
    log(f"  src   {address}")


# etag next to the file, the server answers 304 when it hasn't changed
def _download(url, file):
    tag = file.with_name(file.name + ".etag")
    req = urllib.request.Request(url)
    if file.exists() and tag.exists():
        req.add_header("If-None-Match", tag.read_text())
    try:
        r = urllib.request.urlopen(req)
    except urllib.error.HTTPError as e:
        if e.code == 304:
            log(f"  have  {url}")
            return
        raise BuildError(f"download: {url}: {e}")
    log(f"  get   {url}")
    file.parent.mkdir(parents=True, exist_ok=True)
    part = file.with_name(file.name + ".part")
    with r, open(part, "wb") as f:
        shutil.copyfileobj(r, f)
    part.replace(file)
    if r.headers.get("ETag"):
        tag.write_text(r.headers["ETag"])
    elif tag.exists():
        tag.unlink()


def _unzip(zpath, name=None):
    to = TEMP / (name or zpath.stem).lower()
    if to.exists():
        shutil.rmtree(to)
    to.mkdir(parents=True)
    with zipfile.ZipFile(zpath) as z:
        for info in z.infolist():
            if any(_isjunk(n) for n in info.filename.split("/")):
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
# "*:/x" -> every drive, for the glob based patch/eol/delete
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


# relative to the previous dst
def dst(path):
    global _dst
    d = _out(path, _dst)
    if d != OUT and OUT not in d.parents:
        raise BuildError(f"dst: {path} is outside out/")
    _dst = d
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
    if _isjunk(s.name):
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
        if _isjunk(f.name):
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


PRGFLAGS = {"fastload": 0x01, "ttload": 0x02, "ttmem": 0x04, "ttram": 0x06}
PRGPROT  = {"private": 0x00, "global": 0x10, "super": 0x20, "readable": 0x30}


# "0x1234" set all, "+0x1000" / "-0x1000" bits, "+ttram" / "-fastload" names, "readable" memprot
def prgflags(pattern, spec):
    matches = sorted(glob.glob(str(_out(pattern, _dst))))
    if not matches:
        raise BuildError(f"prgflags: nothing matches '{pattern}'")
    for m in matches:
        f = Path(m)
        data = bytearray(f.read_bytes())
        if data[0:2] != b"\x60\x1a":
            raise BuildError(f"prgflags: {f.relative_to(OUT)} is not a program")
        old = flags = int.from_bytes(data[22:26], "big")
        for t in spec.lower().split():
            op = t[0] if t[0] in "+-" else ""
            name = t[len(op):]
            if name in PRGPROT and not op:
                flags = (flags & ~0x30) | PRGPROT[name]
                continue
            if name in PRGFLAGS:
                bits = PRGFLAGS[name]
            elif name.startswith("0x"):
                bits = int(name, 16)
            else:
                raise BuildError(f"prgflags: unknown '{t}'")
            if op == "+":
                flags |= bits
            elif op == "-":
                flags &= ~bits
            elif name in PRGFLAGS:
                raise BuildError(f"prgflags: '{t}' needs + or -")
            else:
                flags = bits
        data[22:26] = flags.to_bytes(4, "big")
        f.write_bytes(data)
        log(f"  flags {f.relative_to(OUT)} {old:08x} -> {flags:08x}")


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


# finder can drop junk into out/ while the build runs
def _outfiles():
    return [f for f in sorted(OUT.rglob("*")) if not any(_isjunk(n) for n in f.relative_to(OUT).parts)]


def zip_output(zname):
    with zipfile.ZipFile(zname, "w", zipfile.ZIP_DEFLATED) as z:
        for f in _outfiles():
            z.write(f, zname.stem + "/" + str(f.relative_to(OUT)))
    log(f"wrote {zname.name}")


def write_file_list(fname):
    lines = []
    for f in _outfiles():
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
    now = {str(f.relative_to(OUT)): zlib.crc32(f.read_bytes()) for f in _outfiles() if f.is_file()}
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


# -------------------------------------------------------------------
# disk image
# -------------------------------------------------------------------

# max 4 partitions
#   "pc"     mbr
#   "atari"  ahdi root sector, byteswapped as written through atari ide
IMAGE_TYPE = "pc"

# out/drive_<x> folders, mb, fat, label
# several folders can be merged, ex: "cd" = drive_c + drive_d
IMAGE_PARTS = [
    ("c",  500, "fat16", "SYSTEM"),
    ("d", 3000, "fat32", "DATA"),
]

# image only files, written in order
IMAGE_FILES = [
	# auto programs
	("c:/tools/xboot32e/xboot.prg", "c:/auto/"),		# xboot
	("c:/gemsys/magic/magxboot.prg", "c:/auto/"),		# magic
	("c:/nova/rvnova.prg", "c:/auto/"),					# rvnova
	("c:/raven/drivers/isa_bios.prg", "c:/auto/"),		# isa_bios
	("c:/rvsnd/rvsnd.prg", "c:/auto/"),					# rvsnd
	("c:/mint/1-19-cur/mint060.prg", "c:/auto/"),		# mint
	("c:/tools/fat32/fat32.prg", "c:/auto/"),			# fat32

	# sta_vdi with monaco fonts active
	("/dist/packages/image/sta_vdi.inf", "c:/auto/"),

	# other files
	("/dist/packages/image/xboot", "c:/"),
]

def make_image(name):
    if IMAGE_TYPE not in ("pc", "atari"):
        raise BuildError(f"image: unknown type '{IMAGE_TYPE}'")
    if len(IMAGE_PARTS) > 4:
        raise BuildError("image: max 4 partitions")
    img = HERE / (name + ".img")
    os.environ["MTOOLS_SKIP_CHECK"] = "1"
    files = image_files()

    root = bytearray(512)
    parts = []
    lba = 2048
    for i, (drive, mib, kind, label) in enumerate(IMAGE_PARTS):
        size = mib * 2048
        if kind not in ("fat16", "fat32"):
            raise BuildError(f"image: unknown partition type '{kind}'")
        ss = 512
        if kind == "fat16" and IMAGE_TYPE == "atari":
            kind = "tos"
            while size * 512 // ss > 65535:
                ss *= 2
            if ss > 32768:
                raise BuildError(f"image: tos partition {drive}: is too big")
        if IMAGE_TYPE == "pc":
            e = 446 + i * 16
            root[e:e + 8] = bytes([0x00, 0xfe, 0xff, 0xff, 0x0c if kind == "fat32" else 0x06, 0xfe, 0xff, 0xff])
            root[e + 8:e + 16] = lba.to_bytes(4, "little") + size.to_bytes(4, "little")
        else:
            e = 0x1c6 + i * 12
            pid = b"F32" if kind == "fat32" else b"GEM" if size < 65536 else b"BGM"
            root[e:e + 12] = b"\x01" + pid + lba.to_bytes(4, "big") + size.to_bytes(4, "big")
        parts.append((drive, lba, size, kind, ss, label))
        lba += size
    if IMAGE_TYPE == "pc":
        root[510:512] = b"\x55\xaa"
    else:
        root[0x1c2:0x1c6] = lba.to_bytes(4, "big")
    with open(img, "wb") as f:
        f.truncate(lba * 512)
        f.write(root)

    for drive, lba, size, kind, ss, label in parts:
        log(f"[image {drive}: {size // 2048}MiB {kind}" + (f" {ss} byte sectors]" if ss > 512 else "]"))
        if kind == "tos":
            fmt = ["-A", "-F", 16, "-S", ss, "-s", 2]
        else:
            fmt = ["-F", kind[3:], "-h", lba]
        run("mkfs.fat", *fmt, "--offset", lba * 512 // ss, "-n", label, img, size // 2)
        at = f"{img}@@{lba * 512}"
        stage = TEMP / "image" / drive
        if stage.exists():
            shutil.rmtree(stage)
        stage.mkdir(parents=True)
        for d in drive:
            root = OUT / ("drive_" + d)
            if root.exists():
                image_stage(root, stage)
        for f, d, part, rel in files:
            if part == drive and (stage / rel).exists():
                if (stage / rel).is_dir():
                    raise BuildError(f"image: {d}:/{rel} is a folder on the image")
                (stage / rel).unlink()
                log(f"  repl  {d}:/{rel}")
        items = sorted(stage.iterdir())
        if items:
            run("mcopy", "-Q", "-s", "-m", "-i", at, *items, "::/")
        image_write_files(at, drive, stage, files)

    if IMAGE_TYPE == "atari":
        image_swap(img)

    zname = img.with_suffix(".zip")
    with zipfile.ZipFile(zname, "w", zipfile.ZIP_DEFLATED) as z:
        z.write(img, img.name)
    log(f"wrote {img.name}, {zname.name}")


def image_stage(root, stage):
    def ignore(p, names):
        return [n for n in names if _isjunk(n)]

    def copy_new(s, t):
        if os.path.exists(t):
            raise BuildError(f"image: {Path(s).relative_to(OUT)} is already staged from another drive")
        return shutil.copy2(s, t)

    shutil.copytree(root, stage, ignore=ignore, copy_function=copy_new, dirs_exist_ok=True)


def image_swap(img):
    log("[image byteswap]")
    chunk = 1 << 20
    with open(img, "r+b") as f:
        pos = 0
        while True:
            a = f.read(chunk)
            if not a:
                break
            if a.count(0) != len(a):
                b = bytearray(len(a))
                b[0::2] = a[1::2]
                b[1::2] = a[0::2]
                f.seek(pos)
                f.write(b)
            pos += len(a)
            f.seek(pos)


# (file, letter, partition, path), folders expanded, replaces files already on the drive
def image_files():
    files = []
    seen = set()
    for src, to in IMAGE_FILES:
        f = _out(src, None) if src[1:2] == ":" else ROOT / src.lstrip("/")
        if not f.exists():
            raise BuildError(f"image: {src} does not exist")
        if to[1:2] != ":":
            raise BuildError(f"image: {to} has no drive")
        d = to[0].lower()
        part = next((p[0] for p in IMAGE_PARTS if d in p[0]), None)
        if part is None:
            raise BuildError(f"image: no partition holds {d}:")
        if to.endswith("/"):
            to += f.name
        to = to[2:].strip("/").lower()
        if f.is_dir():
            sub = [s for s in sorted(f.rglob("*")) if s.is_file() and not any(_isjunk(n) for n in s.relative_to(f).parts)]
            pairs = [(s, to + "/" + s.relative_to(f).as_posix().lower()) for s in sub]
        else:
            pairs = [(f, to)]
        for s, rel in pairs:
            if (part, rel) in seen:
                raise BuildError(f"image: {d}:/{rel} is listed twice")
            seen.add((part, rel))
            files.append((s, d, part, rel))
    return files


def image_write_files(at, drive, stage, files):
    made = set()
    for f, d, part, rel in files:
        if part != drive:
            continue
        parts = rel.split("/")
        for i in range(1, len(parts)):
            sub = "/".join(parts[:i])
            if sub not in made and not (stage / sub).is_dir():
                run("mmd", "-i", at, "::/" + sub)
            made.add(sub)
        run("mcopy", "-Q", "-m", "-i", at, f, "::/" + rel)
        log(f"  file  {d}:/{rel}")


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
        for f in HERE.glob("ravendisk_*.*"):
            f.unlink()
        return

    if "--publish" in flags:
        publish(sorted(HERE.glob("raven_*.zip"))[-1])
        return

    iname = time.strftime("ravendisk_%Y%m%d")
    if "--image" in flags:
        try:
            make_image(iname)
        except (BuildError, subprocess.CalledProcessError) as e:
            log(f"\nerror in image: {e}")
            sys.exit(1)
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

    # second try for a .DS_Store finder writes while the tree is deleted
    if OUT.exists():
        shutil.rmtree(OUT, ignore_errors=True)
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
        try:
            make_image(iname)
        except (BuildError, subprocess.CalledProcessError) as e:
            log(f"\nerror in image: {e}")
            sys.exit(1)
        if "--release" in flags:
            publish(zname)


if __name__ == "__main__":
    main()
