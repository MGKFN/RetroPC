#!/usr/bin/env python3
"""Build images/freedos.img: a 1.44 MB FreeDOS floppy for Retro PC. 1.1.0.

    python3 tools/make_freedos_img.py images/freedos.img [cache folder]

The FreeDOS programs come from the FreeDOS project's own archive on
gitlab.com/FreeDOS, each at a fixed commit, unchanged; every one of those
repositories holds the program and its source. The boot sector is the
FreeDOS kernel's boot/boot.asm. Needs git, nasm and mtools. The same
commits give the same image, byte for byte.
"""
import hashlib, os, subprocess, sys, tempfile

GL = "https://gitlab.com/FreeDOS/"
# repository, commit, licence, [(file in it, name on the floppy)]
PARTS = [
    ("base/kernel", "001a5b6fcb9bcf26d6893a3a91c4b54b5ed8151f", "GPL 2 or later",
     [("BIN/KERNL86.SYS", "KERNEL.SYS"), ("DOC/KERNEL/COPYING", "COPYING")]),
    ("base/freecom", "f8e432bda4f63282b8a172df0fb4c547d1edfae3", "GPL 2 or later",
     [("BIN/COMMAND.COM", "COMMAND.COM")]),
    ("base/edit-freedos", "12fa1b887f6c05e02331a2093733f8c6cb704d60", "GPL 2",
     [("BIN/EDIT.EXE", "DOS/EDIT.EXE")]),
    ("base/ctmouse", "94d52bc068307e5ef13b0aac80809b114c2cc46f", "GPL 2",
     [("BIN/CTMOUSE.EXE", "DOS/CTMOUSE.EXE")]),
    ("base/debug", "663607c4cce0860828727ad1f04355ce079c65d6", "MIT",
     [("BIN/DEBUG.COM", "DOS/DEBUG.COM"), ("LICENSE", "DOS/DEBUG.TXT")]),
    ("base/mem", "9018cf20ae50c77921e475e1cef426b5691f3e1d", "GPL 2",
     [("BIN/MEM.EXE", "DOS/MEM.EXE")]),
    ("base/more", "0b36fbdfef4a2ef7fc4edd04553c5f3011cb6902", "GPL 2",
     [("BIN/MORE.EXE", "DOS/MORE.EXE")]),
    ("base/tree-freedos", "9f6625bb1f4ec37ff63a5aff2827d36738f6d059", "GPL",
     [("BIN/TREE.COM", "DOS/TREE.COM")]),
    ("base/choice", "8fae16d0d38d2c716b617d844d43cabcc1cff0d3", "GPL 2",
     [("BIN/CHOICE.EXE", "DOS/CHOICE.EXE")]),
    ("base/find", "508a928da6a9c2da96ddfeb098498553ccda7bb2", "GPL 2",
     [("BIN/FIND.COM", "DOS/FIND.COM")]),
    ("base/sort", "4de1266687065b6383548ab9579b2dc0353c933b", "GPL 2",
     [("BIN/SORT.EXE", "DOS/SORT.EXE")]),
    ("base/attrib", "a6ecefdb446d0cb1df51a4db42e55ffa46791cfe", "GPL 2",
     [("BIN/ATTRIB.COM", "DOS/ATTRIB.COM")]),
    ("base/xcopy", "17ac1cb3f65d5323364005ea6b75688bb19a2b64", "GPL 2",
     [("BIN/XCOPY.EXE", "DOS/XCOPY.EXE")]),
    ("games/blkdrop", "e22e7ace98d5ec20c486cc95989df06a06dc875e", "BSD, 3 clauses",
     [("GAMES/BLKDROP/BLKDROP.EXE", "GAMES/BLKDROP.EXE"), ("LICENSE", "GAMES/BLKDROP.TXT")]),
    ("games/psrinvad", "7863a15a2ee1550c7ec84ff15f83bf52da4c2b88", "free to pass on with its source, says the author",
     [("GAMES/PSRINVAD/INVADERS.COM", "GAMES/INVADERS.COM"), ("GAMES/PSRINVAD/INVADERS.DOC", "GAMES/INVADERS.TXT")]),
    ("games/senet", "7e109fd1b731a7bc563887b65efd097e09217be5", "GPL 2",
     [("GAMES/SENET/SENET.EXE", "GAMES/SENET.EXE")]),
    ("games/sudoku86", "89e81705449c02daf251450810fbbf53f5d945e6", "BSD, 2 clauses",
     [("GAMES/SUDOKU86/SUDOKU86.EXE", "GAMES/SUDOKU86.EXE"), ("GAMES/SUDOKU86/SUDOKU86.DAT", "GAMES/SUDOKU86.DAT"), ("GAMES/SUDOKU86/SUDOKU86.LEV", "GAMES/SUDOKU86.LEV"), ("GAMES/SUDOKU86/README.TXT", "GAMES/README.TXT")]),
    ("games/zmiy", "14df7ef4f745b5df73754d15f3d6fd7b6dcd3bab", "BSD, 2 clauses",
     [("GAMES/ZMIY/ZMIY.EXE", "GAMES/ZMIY.EXE"), ("GAMES/ZMIY/ZMIY.TXT", "GAMES/ZMIY.TXT")]),
]
CONFIG = """!SWITCHES=/N
FILES=20
BUFFERS=10
LASTDRIVE=E
SHELL=A:\\COMMAND.COM A:\\ /E:512 /P=A:\\AUTOEXEC.BAT
"""
AUTOEXEC = """@ECHO OFF
PATH A:\\;A:\\DOS;A:\\GAMES
SET DIRCMD=/OGN
PROMPT $P$G
CTMOUSE > NUL
CLS
ECHO FreeDOS, on Retro PC.
ECHO.
ECHO   DIR           what is on the disk
ECHO   ?             the commands
ECHO   EDIT          an editor (the mouse works, Alt opens the menu)
ECHO   MEM  TREE  DEBUG  MORE  SORT  FIND  XCOPY  ATTRIB  CHOICE
ECHO.
ECHO   Games:  BLKDROP   blocks fall, the mouse clears them
ECHO           INVADERS  the aliens are coming down
ECHO           SUDOKU86  for the mouse
ECHO           SENET     a board game from ancient Egypt
ECHO           ZMIY      a snake
ECHO.
"""


def sh(*a, **k):
    return subprocess.run(a, check=True, capture_output=True, **k).stdout


def main(out, cache):
    os.makedirs(cache, exist_ok=True)
    env = dict(os.environ, SOURCE_DATE_EPOCH="1798588800", TZ="UTC", MTOOLS_SKIP_CHECK="1")
    texts, files = [], []
    for repo, commit, lic, items in PARTS:
        d = os.path.join(cache, repo.replace("/", "-"))
        if not os.path.isdir(d):
            os.makedirs(d)
            sh("git", "-C", d, "init", "-q")
            sh("git", "-C", d, "fetch", "-q", "--depth", "1", GL + repo, commit)
        sh("git", "-C", d, "-c", "advice.detachedHead=false", "checkout", "-q", "-f", commit)
        for src, dst in items:
            files.append((os.path.join(d, src), dst))
        texts.append("%-22s %s\r\n    %s%s\r\n    commit %s\r\n" % (repo.split("/")[1], lic, GL, repo, commit))
    with tempfile.TemporaryDirectory() as t:
        k = os.path.join(cache, "base-kernel/SOURCE/KERNEL/boot/boot.asm")
        sh("nasm", "-dISFAT12", os.path.abspath(k), "-o", t + "/boot.bin")
        img = t + "/f.img"
        open(img, "wb").write(bytes(1474560))
        sh("mformat", "-i", img, "-f", "1440", "-N", "20261230", "-v", "FREEDOS", "::", env=env)
        b = bytearray(open(img, "rb").read())
        boot = open(t + "/boot.bin", "rb").read()
        assert len(boot) == 512
        b[0:3] = boot[0:3]
        b[0x3E:512] = boot[0x3E:512]
        open(img, "wb").write(b)
        sh("mmd", "-i", img, "::DOS", "::GAMES", env=env)

        def put(path, dst, data=None):
            if data is not None:
                path = t + "/x"
                open(path, "wb").write(data)
            os.chmod(path, 0o644)
            tmp = t + "/y"
            open(tmp, "wb").write(open(path, "rb").read())
            os.utime(tmp, (1798588800, 1798588800))
            sh("mcopy", "-m", "-i", img, tmp, "::" + dst, env=env)
        for p, dst in files:            # KERNEL.SYS first
            put(p, dst)
        put(None, "FDCONFIG.SYS", CONFIG.replace("\n", "\r\n").encode())
        put(None, "AUTOEXEC.BAT", AUTOEXEC.replace("\n", "\r\n").encode())
        # it looks for its levels in the folder it is started from
        put(None, "SUDOKU86.BAT", b"@ECHO OFF\r\nCD \\GAMES\r\nSUDOKU86.EXE\r\nCD \\\r\n")
        put(None, "SOURCES.TXT", ("Everything on this disk is free software, unchanged. The source of each\r\n"
            "program is in the same place as the program:\r\n\r\n" + "\r\n".join(texts)).encode())
        d = open(img, "rb").read()
    open(out, "wb").write(d)
    print(out, len(d), hashlib.sha256(d).hexdigest())


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2] if len(sys.argv) > 2 else "build/freedos")
