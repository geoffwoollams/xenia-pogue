#!/usr/bin/env python3
"""Installs made-up downloadable content and updates, without a game. Run by tests/run.sh.
usage: tests/content.py FOLDER_WITH_XENIA-POGUE"""
import hashlib, json, os, struct, subprocess, sys, tempfile
from pathlib import Path

work = tempfile.TemporaryDirectory()
root = Path(work.name)
program_path = Path(sys.argv[1]).resolve() / "xenia-pogue"
data = root / "data"
everybodys = data / "content/0000000000000000"
failed = 0


def check(what, good, said=""):
    global failed
    if not good:
        failed += 1
        print(f"FAILED: {what} {said}")


def run(*args):
    done = subprocess.run([program_path, "content", *map(str, args)], capture_output=True, text=True, env={**os.environ, "XENIA_POGUE_DATA": str(data)})
    return done.returncode, done.stdout, done.stderr


def package(name, kind=2, title=0x12345678, media=7, content_id=b"\1" * 20, blocks=3, words="Extra", magic=b"LIVE", inside=("file", b""), disc=(0, 0)):
    p = bytearray(0xB000 + 0x1000 * blocks)
    p[0:4] = magic
    p[0x32C:0x340] = content_id
    struct.pack_into(">II", p, 0x340, 0x971A, kind)
    struct.pack_into(">Q", p, 0x34C, len(p) - 0xA000)
    struct.pack_into(">I", p, 0x354, media)
    struct.pack_into(">I", p, 0x360, title)
    p[0x366:0x368] = bytes(disc)
    p[0x379:0x37F] = bytes([0x24, 0, 1, 1, 0, 0])
    struct.pack_into(">I", p, 0x379 + 0x1C, blocks)
    p[0x411:0x411 + 2 * len(words)] = words.encode("utf-16-be")
    p[0x1691:0x1691 + 8] = "Game".encode("utf-16-be")
    # the list of blocks, then the list of files with one file in it
    for i in range(blocks):
        p[0xA000 + 0x18 * i + 0x15:0xA000 + 0x18 * i + 0x18] = (i + 1 if 0 < i < blocks - 1 else 0xFFFFFF).to_bytes(3, "big")
    p[0xB000:0xB000 + len(inside[0])] = inside[0].encode()
    p[0xB028] = len(inside[0])
    p[0xC000:0xC000 + len(inside[1])] = inside[1]
    p[0xB029:0xB02C] = p[0xB02C:0xB02F] = (blocks - 1).to_bytes(3, "little")
    p[0xB02F:0xB032] = (1).to_bytes(3, "little")
    p[0xB032:0xB034] = b"\xff\xff"
    struct.pack_into(">I", p, 0xB034, 0x1000 * (blocks - 1))
    path = root / name
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(p)
    return path


extra = package("in/any name", words="Zoë's pack")
update = package("in/deeper/TU_1.0001", kind=0xB0000, content_id=b"\2" * 20)
package("in/a game", kind=0x7000)
(root / "in/notes.txt").write_text("LIVE")
file, other = "01" * 20 + "12", "02" * 20 + "12"

status, out, said = run("list", root / "in")
found = json.loads(out)
check("what is there", status == 0 and [(f["kind"], f["title_id"], f["name"], f["game"], f["file"], f["whole"], f["installed"], f["fits"]) for f in found] == [
    ("dlc", "12345678", "Zoë's pack", "Game", file, True, False, "unknown"), ("update", "12345678", "Extra", "Game", other, True, False, "unknown")], out + said)
deepest = "/".join(["deep/1"] + [str(i) for i in range(2, 13)])
package(f"{deepest}/found")
package(f"{deepest}/13/too deep")
check("how deep it looks", [Path(f["path"]).name for f in json.loads(run("list", root / "deep")[1])] == ["found"])
for name, media, disc in [("one", 1, (1, 1)), ("other", 2, (1, 1)), ("first", 3, (1, 2)), ("second", 4, (2, 2)), ("old", 5, (0, 0))]:
    package(f"discs/{name}", kind=0x7000, media=media, disc=disc)
done = subprocess.run([program_path, "info", str(root / "discs")], capture_output=True, text=True, env={**os.environ, "XENIA_POGUE_DATA": str(data)})
games = {tuple(Path(d).name for d in g["discs"]): (g["disc_numbers"], g["disc_count"]) for g in json.loads(done.stdout)}
check("games with one id, and one on two discs", games == {("one",): ([1], 1), ("other",): ([1], 1), ("first", "second"): ([1, 2], 2), ("old",): ([0], 0)}, done.stdout)
check("nothing there", run("list", root / "none")[:2] == (0, "[]\n") and run("install", root / "none")[0] == 1)

status, out, said = run("install", root / "in", "--progress")
lines = out.splitlines()
last = lines.index('{"progress": null}')
check("installed", status == 0 and all("progress" in json.loads(l) for l in lines[:last]) and
      all(f["installed"] for f in json.loads("\n".join(lines[last + 1:]))), out + said)
place = everybodys / "12345678/00000002" / file
check("where the console has it", place.read_bytes() == extra.read_bytes() and (everybodys / "12345678/000B0000" / other).is_file())
check("a file of its own", place.stat().st_ino != extra.stat().st_ino and not place.is_symlink() and extra.is_file())
check("nothing left over", sorted(p.name for p in data.iterdir()) == ["content"], list(data.iterdir()))
before = place.stat().st_mtime_ns
check("installed again", run("install", extra)[0] == 0 and place.stat().st_mtime_ns == before)
place.write_bytes(b"cut")
check("one that was cut short is replaced", run("install", extra)[0] == 0 and place.read_bytes() == extra.read_bytes())

# those for a game, and those that aren't
game = root / "in/a game"
fits = lambda f, g: [(i["fits"], i["why"]) for i in json.loads(run("list", f, "--game", g)[1])]
check("for a game", fits(extra, game) == [("yes", "")] and fits(update, game) == [("yes", "")])
check("for another edition", fits(package("edition", kind=0xB0000, media=8), game) == [("unknown", "another-edition")])

# the game's program says whether it takes an update that was made for another edition
def program(signature, options):
    p = bytearray(0x600)
    struct.pack_into(">4sIIIII", p, 0, b"XEX2", 1, 0x600, 0, 0x200, len(options))
    at = 0x400
    for i, (key, data) in enumerate(options):
        struct.pack_into(">II", p, 0x18 + 8 * i, key, at)
        p[at:at + len(data)] = data
        at += len(data)
    p[0x208:0x308] = signature
    return bytes(p)


signature = bytes(range(256))
(root / "unpacked").mkdir()
(root / "unpacked/default.xex").write_bytes(program(signature, [(0x40006, struct.pack(">IIIIBBBBI", 7, 1, 1, 0x12345678, 0, 0, 1, 1, 0))]))
package("unpacked/DLC/more")
package("unpacked/content/0000000000000000/12345678/00000002/its own")
check("beside a game's program", [Path(f["path"]).name for f in json.loads(run("list", root / "unpacked")[1])] == ["more"])
for name, words, expected in (("made", signature, ("yes", "")), ("other", b"\3" * 256, ("no", "another-edition"))):
    delta = struct.pack(">III20s16s", 0x58, 0x100, 1, hashlib.sha1(words).digest(), b"").ljust(0x58, b"\0")
    one = package("updates/" + name, kind=0xB0000, media=8, inside=("default.xexp", program(b"\4" * 256, [(0x5FF, delta)])))
    check("an update for another edition", fits(one, root / "unpacked") == [expected], fits(one, root / "unpacked"))
own = package("updates/own", kind=0xB0000, media=7)
exact = lambda f: {Path(i["path"]).name: (i["fits"], i["exact"]) for i in json.loads(run("list", f, "--game", root / "unpacked")[1])}
check("made for this very edition", exact(root / "updates") == {"made": ("yes", False), "other": ("no", False), "own": ("yes", True)}, exact(root / "updates"))
stranger = package("stranger", title=0x11111111)
check("for another game", fits(stranger, game) == [("no", "another-game")] and run("install", stranger, "--game", game)[0] == 1 and
      not (everybodys / "11111111").exists())
check("a game that isn't there", run("list", extra, "--game", root / "none")[0] == 1)

# damaged ones: nothing of them is installed
cut = package("bad/cut", title=0x22222222)
os.truncate(cut, 0xD000)
circle = bytearray(package("circle", title=0x33333333, blocks=5).read_bytes())
circle[0xA000 + 0x18 * 3 + 0x15:0xA000 + 0x18 * 4] = (1).to_bytes(3, "big")
struct.pack_into(">I", circle, 0xB034, 0xFFFFFFF)
(root / "bad/circle").write_bytes(circle)
package("bad/sound", title=0x22222222)
for bad in (cut, root / "bad/circle", root / "bad"):
    status, out, said = run("install", bad)
    check("a damaged one", status == 1 and "damaged or incomplete" in said and sorted(p.name for p in everybodys.iterdir()) == ["12345678"], said)
nameless = package("..name", content_id=b"\0" * 20, title=0x44444444)
check("one without a name", run("install", nameless)[0] == 1 and not (everybodys / "44444444").exists())

# what a stopped one left goes with the next
(data / "installing/999999999").mkdir(parents=True)
(data / "installing/999999999/part").write_text("x")
check("one that was stopped", run("install", extra)[0] == 0 and run("install", package("next", title=0x55555555))[0] == 0 and not (data / "installing").exists())

installed = json.loads(run("installed", "12345678")[1])
check("those that are installed", [i["file"] for i in installed] == [file, other] and len(json.loads(run("installed")[1])) == 3)
(everybodys / "12345678/00000001").mkdir()
for wrong in ("../00000001", "", ".", "00000001"):
    check("only what is installed is removed", run("remove", "12345678", wrong)[0] == 1)
check("removed", run("remove", "12345678", file)[0] == 0 and not place.parent.exists() and run("remove", "12345678", file)[0] == 1)
check("a save stays", run("remove", "12345678", other)[0] == 0 and [p.name for p in (everybodys / "12345678").iterdir()] == ["00000001"])
done = subprocess.run([program_path, "launch", "/nonexistent", "--content", str(extra)], capture_output=True, env={**os.environ, "XENIA_POGUE_DATA": str(data)})
check("content for a game that isn't there", done.returncode == 1)
for wrong in ((), ("list",), ("install",), ("remove", "12345678"), ("remove", "../../..", "x"), ("installed", "x"), ("other", "x"), ("list", "x", "--what")):
    check("a wrong call", run(*wrong)[0] == 2, wrong)

print("downloadable content:", "FAILED" if failed else "passed")
sys.exit(1 if failed else 0)
