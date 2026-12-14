#!/usr/bin/env python3
"""Builds Finpulse on Windows with the Zig toolchain (clang + MinGW-w64 headers), no CMake, no Visual Studio.
Needs Python 3 and the ziglang package (pip install ziglang) once; nothing else.

  python tools/build_zig.py            -> dist/Finpulse.exe (and the offline import check)
  python tools/build_zig.py tests      -> build/zig/finpulse_tests.exe, then runs it
  python tools/build_zig.py all        -> both
Objects are cached in build/zig/obj and rebuilt only when a source or one of its headers changes."""
import concurrent.futures as cf
import os, pathlib, shutil, subprocess, sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
OUT = ROOT / "build" / "zig"
OBJ = OUT / "obj"
ZIG = [sys.executable, "-m", "ziglang"]
TARGET = ["-target", "x86_64-windows-gnu"]
DEFS = ["-DUNICODE", "-D_UNICODE", "-DWIN32_LEAN_AND_MEAN", "-DNOMINMAX", "-D_WIN32_WINNT=0x0a00", "-DWINVER=0x0a00"]
SQLITE = ["-DSQLITE_THREADSAFE=2", "-DSQLITE_DQS=0", "-DSQLITE_DEFAULT_FOREIGN_KEYS=1", "-DSQLITE_OMIT_LOAD_EXTENSION",
          "-DSQLITE_OMIT_DEPRECATED", "-DSQLITE_OMIT_SHARED_CACHE", "-DSQLITE_ENABLE_FTS5", "-DSQLITE_SECURE_DELETE",
          "-DSQLITE_TEMP_STORE=3", "-DSQLITE_DEFAULT_MEMSTATUS=0", "-DSQLITE_LIKE_DOESNT_MATCH_BLOBS",
          "-DSQLITE_DEFAULT_WAL_SYNCHRONOUS=2", "-DCODEC_TYPE=CODEC_TYPE_CHACHA20"]
# third-party folders go after the system headers: sqlite3mc has a file named "version" that would shadow <version>
INC = ["-I" + str(ROOT / "src")] + ["-idirafter" + str(ROOT / p) for p in ("third_party/sqlite3mc", "third_party/argon2/include")]
COMMON = TARGET + ["-O2", "-municode"] + DEFS + SQLITE + INC
CXX = ["-std=c++20"]
STRICT = ["-fno-exceptions", "-fno-rtti"]
WARN = ["-Wall", "-Wextra", "-Wno-unused-parameter", "-Wno-missing-field-initializers", "-Wno-unknown-pragmas",
        "-Wno-cast-function-type-mismatch", "-Wno-unused-private-field", "-Wno-c99-designator", "-Wno-character-conversion",
        "-Wno-missing-braces", "-Wno-unused-const-variable", "-Wno-nullability-completeness"]
QUIET = ["-w"]
LIBS = ["bcrypt", "crypt32", "advapi32", "d2d1", "dwrite", "d3d11", "dxgi", "dwmapi", "uxtheme", "shcore", "imm32", "ole32",
        "oleaut32", "shell32", "shlwapi", "comdlg32", "windowscodecs", "wtsapi32", "user32", "gdi32", "uuid"]


def rel(p):
    return str(pathlib.Path(p).relative_to(ROOT)).replace("\\", "/")


def sources():
    g = lambda pat: sorted(ROOT.glob(pat))
    units = [(ROOT / "third_party/sqlite3mc/sqlite3mc_amalgamation.c", ["-std=c11"] + QUIET)]
    a2 = ["-I" + str(ROOT / "third_party/argon2/src"), "-std=c11"] + QUIET
    for f in ("argon2.c", "core.c", "encoding.c", "ref.c", "thread.c", "blake2/blake2b.c"):
        units.append((ROOT / "third_party/argon2/src" / f, a2))
    for d in ("src/core", "src/crypto", "src/storage", "src/services"):
        for f in g(d + "/*.cpp"):
            units.append((f, CXX + STRICT + WARN))
    return units


def app_sources():
    g = lambda pat: sorted(ROOT.glob(pat))
    return [(f, CXX + STRICT + WARN) for d in ("src/ui", "src/app") for f in g(d + "/*.cpp")]


def obj_of(src):
    return OBJ / (rel(src).replace("/", "_") + ".o")


def stale(src, obj):
    if not obj.exists():
        return True
    t = obj.stat().st_mtime
    dep = obj.with_suffix(".d")
    if not dep.exists():
        return True
    text = dep.read_text(encoding="utf-8", errors="replace").replace("\\\n", " ")
    files = text.split(":", 1)[1].split() if ":" in text else []
    for f in files:
        f = f.replace("\\ ", " ")
        try:
            if os.path.getmtime(f) > t:
                return True
        except OSError:
            return True
    return False


def compile_one(unit):
    src, flags = unit
    obj = obj_of(src)
    if not stale(src, obj):
        return src, True, ""
    cmd = ZIG + ["c++" if src.suffix == ".cpp" else "cc"] + COMMON + flags + \
        ["-MMD", "-MF", str(obj.with_suffix(".d")), "-c", str(src), "-o", str(obj)]
    p = subprocess.run(cmd, capture_output=True, text=True, encoding="utf-8", errors="replace")
    return src, p.returncode == 0, (p.stdout + p.stderr).strip()


def compile_all(units):
    OBJ.mkdir(parents=True, exist_ok=True)
    ok = True
    with cf.ThreadPoolExecutor(max_workers=os.cpu_count() or 4) as ex:
        for src, good, out in ex.map(compile_one, units):
            if out:
                print(f"--- {rel(src)}\n{out}")
            if not good:
                ok = False
                print(f"FAILED: {rel(src)}")
    return ok


def run(cmd, **kw):
    return subprocess.run(cmd, **kw).returncode == 0


def build_app(base_units):
    units = base_units + app_sources()
    if not compile_all(units):
        return False
    exe = OUT / "Finpulse.exe"
    objs = [str(obj_of(s)) for s, _ in units]
    rdir = ROOT / "src/resources"
    res = OUT / "finpulse.res"
    if not res.exists() or res.stat().st_mtime < max(f.stat().st_mtime for f in rdir.iterdir() if f.is_file()):
        if not run(ZIG + ["rc", "/fo", str(res), "finpulse.rc"], cwd=str(rdir)):   # paths relative to the .rc folder
            print("resource compile FAILED"); return False
    cmd = ZIG + ["c++"] + TARGET + ["-municode", "-mwindows", "-Wl,--subsystem,windows", "-Wl,--dynamicbase", "-Wl,--nxcompat", "-Wl,--high-entropy-va", "-s"] + objs + [str(res)] + \
        ["-o", str(exe)] + ["-l" + l for l in LIBS]
    print("linking Finpulse.exe")
    if not run(cmd):
        return False
    chk = OUT / "check_imports.exe"
    if not chk.exists() or chk.stat().st_mtime < (ROOT / "tools/check_imports.cpp").stat().st_mtime:
        if not run(ZIG + ["c++"] + TARGET + ["-std=c++20", "-O2", str(ROOT / "tools/check_imports.cpp"), "-o", str(chk)]):
            return False
    if not run([str(chk), str(exe)]):
        print("offline import check FAILED"); return False
    dist = ROOT / "dist"
    dist.mkdir(exist_ok=True)
    target = dist / "Finpulse.exe"
    try:
        shutil.copy2(exe, target)
    except PermissionError:
        print("dist/Finpulse.exe is in use (close Finpulse); the new build is in build/zig/Finpulse.exe"); return False
    print(f"Done: dist/Finpulse.exe ({target.stat().st_size // 1024} KB)")
    return True


def build_tests(base_units):
    tflags = CXX + STRICT + ["-I" + str(ROOT / "tests")]
    tests = [(ROOT / "tests" / f, tflags) for f in ("tests.cpp",)]
    if not compile_all(base_units + tests):
        return False
    exe = OUT / "finpulse_tests.exe"
    objs = [str(obj_of(s)) for s, _ in base_units + tests]
    if not run(ZIG + ["c++"] + TARGET + ["-municode", "-Wl,--subsystem,console"] + objs + ["-o", str(exe)] +
               ["-l" + l for l in LIBS]):
        return False
    return run([str(exe)], cwd=str(OUT))


def main():
    what = sys.argv[1] if len(sys.argv) > 1 else "app"
    base = sources()
    ok = True
    if what in ("app", "all"):
        ok = build_app(base) and ok
    if what in ("tests", "all"):
        ok = build_tests(base) and ok
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()
