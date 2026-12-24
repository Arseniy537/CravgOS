#!/usr/bin/env python3
"""Параллельная сборка библиотеки third_party/litehtml (+ gumbo) в build/litehtml/liblitehtml.a."""
import os, sys, subprocess, concurrent.futures, pathlib

ROOT = pathlib.Path(__file__).resolve().parent.parent
LH = ROOT / "third_party" / "litehtml"
OUT = ROOT / "build" / "litehtml"
IS_WIN = (os.name == "nt")

COMMON_FLAGS = [
    "-m64", "-fno-exceptions", "-fno-builtin",
    "-fno-stack-protector", "-mno-red-zone", "-mno-stack-arg-probe",
    "-fno-asynchronous-unwind-tables", "-fno-unwind-tables",
    "-fno-tree-loop-distribute-patterns",
    "-Os", "-DCRAVGOS_APP=1", "-DLITEHTML_NO_THREADS=1",
    "-D_GLIBCXX_EXTERN_TEMPLATE=0", "-D_CRTIMP=", "-DNDEBUG",
]
if not IS_WIN:
    COMMON_FLAGS.append("-fPIC")

INC_FLAGS = [
    f"-I{LH / 'include'}",
    f"-I{LH / 'include' / 'litehtml'}",
    f"-I{LH / 'src' / 'gumbo' / 'include'}",
    f"-I{LH / 'src' / 'gumbo' / 'include' / 'gumbo'}",
    f"-I{ROOT / 'sdk'}",
    f"-I{ROOT}",
]

def compile_one(src: pathlib.Path):
    rel = src.relative_to(LH / "src")
    obj = OUT / (str(rel).replace(os.sep, "_").replace("/", "_") + ".o")
    if obj.exists() and obj.stat().st_mtime >= src.stat().st_mtime:
        return obj, 0, ""
    if src.suffix == ".c":
        cmd = ["gcc", "-std=c99", "-Wno-unused-parameter", "-Wno-sign-compare"] + COMMON_FLAGS + INC_FLAGS + ["-c", str(src), "-o", str(obj)]
    else:
        cmd = ["g++", "-std=c++17", "-fno-rtti", "-Wno-unused-parameter", "-Wno-sign-compare", "-Wno-deprecated-declarations"] + COMMON_FLAGS + INC_FLAGS + ["-c", str(src), "-o", str(obj)]
    r = subprocess.run(cmd, capture_output=True, text=True)
    return obj, r.returncode, r.stderr

def main():
    OUT.mkdir(parents=True, exist_ok=True)
    srcs = sorted((LH / "src").glob("*.cpp")) + sorted((LH / "src" / "gumbo").glob("*.c"))
    objs = []
    errors = []
    with concurrent.futures.ThreadPoolExecutor(max_workers=os.cpu_count() or 4) as ex:
        for obj, rc, err in ex.map(compile_one, srcs):
            if rc != 0:
                errors.append((obj.name, err))
            else:
                objs.append(obj)
    if errors:
        print(f"litehtml build FAILED ({len(errors)} file(s)):")
        for nm, err in errors[:5]:
            print(f"--- {nm} ---\n{err[:1200]}")
        sys.exit(1)
    lib = OUT / "liblitehtml.a"
    if lib.exists():
        lib.unlink()
    r = subprocess.run(["ar", "rcs", str(lib)] + [str(o) for o in objs], capture_output=True, text=True)
    if r.returncode != 0:
        print("ar failed:", r.stderr)
        sys.exit(1)
    print(f"{lib}: {lib.stat().st_size} bytes ({len(objs)} objects)")

if __name__ == "__main__":
    main()
