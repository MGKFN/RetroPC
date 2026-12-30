#!/usr/bin/env python3
"""make_sources_zip.py -- the source code of the systems by others.

FreeDOS's parts and ELKS are mostly under the GNU GPL, which wants the
source offered where the program is. This packs it for a release:

    python3 tools/make_sources_zip.py <out.zip> [<cache dir>]

Everything comes at the exact commits that make_freedos_img.py and
images/SOURCES.txt name.
"""
import os, re, subprocess, sys, tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
from make_freedos_img import GL, PARTS


def git(d, *a):
    subprocess.run(["git", "-C", d, *a], check=True, stdout=subprocess.DEVNULL)


def main(out, cache):
    out = os.path.abspath(out)
    text = open(os.path.join(ROOT, "images", "SOURCES.txt")).read()
    elks = re.search(r"github\.com/ghaerr/elks, tag \S+, commit\s+([0-9a-f]{40})", text).group(1)
    todo = [("freedos-" + r.split("/")[1], GL + r, c) for r, c, _, _ in PARTS]
    todo.append(("elks", "https://github.com/ghaerr/elks", elks))
    os.makedirs(cache, exist_ok=True)
    with tempfile.TemporaryDirectory() as t:
        names = []
        for name, url, commit in todo:
            d = os.path.join(cache, "src-" + name)
            if not os.path.isdir(d):
                os.makedirs(d)
                git(d, "init", "-q")
            git(d, "fetch", "-q", "--depth", "1", url, commit)
            f = f"{name}-{commit[:12]}.tar.gz"
            git(d, "archive", "--format=tar.gz", f"--prefix={name}/", "-o", os.path.join(t, f), "FETCH_HEAD")
            names.append(f)
        for n in ("SOURCES.txt", "COPYING-GPL2.txt"):
            open(os.path.join(t, n), "w").write(open(os.path.join(ROOT, "images", n)).read())
            names.append(n)
        if os.path.exists(out):
            os.remove(out)
        subprocess.run(["zip", "-q", "-0", out] + names, cwd=t, check=True)
    print(out, os.path.getsize(out), "bytes,", len(names), "files")


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2] if len(sys.argv) > 2 else os.path.join(tempfile.gettempdir(), "retropc-src"))
