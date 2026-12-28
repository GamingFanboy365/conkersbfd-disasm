"""Dialogue, help, front-end text, cheat phrases, task and level names. See docs/text.md."""
import json
import re
import struct
from pathlib import Path

from .audio import SPEECH, dump, split_speech
from .rom import DEBUGGER_VA, inflate, parse_table

SCENES = {"us": 6, "eu": 6, "debug": 6, "ects": 7}
HELP = {"us": 26, "eu": 26, "debug": 27, "ects": 28}
MENUS = {"us": 28, "eu": 28, "debug": 29, "ects": 30}
MENU_FILES = ("menus", "multiplayer", "chapters", "credits")
TICKS = 60
PAGE_BREAK = {"us": 0xBD, "eu": 0xBD, "debug": 0xBD, "ects": 0xBB}
BUTTONS = {0xA8: "[A]", 0xA9: "[B]", 0xAE: "[Z]", 0xB1: "[stick]"}


def show(data):
    """Bytes to text. Codes with no plain equivalent become {XX}."""
    return "".join(chr(b) if b == 10 or 32 <= b < 127 else BUTTONS.get(b, f"{{{b:02X}}}") for b in data)


def pages(data, split):
    """Split at page breaks; the terminator and its padding are dropped."""
    data = data.split(b"\0")[0]
    return [show(p) for p in data.split(bytes([split]))] if data else []


def strings(data):
    """NUL-terminated strings, each starting on an even offset."""
    out, at = [], 0
    while at < len(data):
        end = data.find(b"\0", at)
        if end < 0:
            raise ValueError("string is not terminated")
        out.append(show(data[at:end]))
        at = end + 2 & ~1
    return out


def entries(rom, base, bad):
    """[(index, rom offset, data)] of the used entries of one table, decompressed.

    Entries that cannot be unpacked are added to bad."""
    out = []
    table = parse_table(rom.data, base)
    if table is None:
        raise ValueError(f"no table at {base:#x}")
    for i, (off, size, flags) in enumerate(table):
        if size:
            data = rom.data[base + off:base + off + size]
            if flags & 1:
                try:
                    data = inflate(rom.data, base + off)[0]
                except ValueError as e:
                    bad.append(f"table {base:#x} entry {i}: {e}")
                    continue
                try:                                    # the prototype's spare languages are packed twice
                    data = inflate(data)[0]
                except (ValueError, struct.error):
                    pass
            out.append((i, base + off, data))
    return out


# -- cutscenes ------------------------------------------------------------------
def scene(data):
    """Decode one cutscene: its text entries and the timed commands of its actors.

    Entry 0 holds four counts: actors, motion tracks, command tracks, texts. The entries are
    2 * actors + motion + commands + texts, in that order."""
    table = parse_table(data, 0)
    if table is None:
        raise ValueError("no entry table")
    parts = [data[o:o + s] for o, s, _ in table]
    actors, motion, tracks, texts = struct.unpack(">4H", parts[0][:8])
    if len(parts) != 1 + 2 * actors + motion + tracks + texts:
        raise ValueError(f"{len(parts)} entries do not match the counts")
    first = len(parts) - texts - tracks
    commands, length = [], 0
    for number, track in enumerate(parts[first:first + tracks]):
        now = None
        if len(track) % 8:
            raise ValueError("command track is not a multiple of 8 bytes")
        for op, delay, a, action, b, c in struct.iter_unpack(">2BH2BH", track):
            if op == 0:                                 # start of a group: absolute time
                now = delay << 16 | a
            elif op == 0xFF:
                length = max(length, a)
            elif op < 0xFD:
                if now is None:
                    raise ValueError("command before the first time stamp")
                now += delay
                commands.append((now, number, op, a, action, b, c))
    commands.sort(key=lambda c: c[0])
    return parts[len(parts) - texts:], commands, length


def cutscenes(rom, lengths):
    """All cutscenes that hold text or speech. lengths: speech id -> seconds."""
    out, bad, used = [], [], {}
    base = rom.section(SCENES[rom.build])[0]
    for level, (off, size, _) in enumerate(parse_table(rom.data, base)):
        if not size:
            continue
        for number, at, data in entries(rom, base + off, bad):
            try:
                texts, commands, length = scene(data)
            except (ValueError, struct.error) as e:
                bad.append(f"cutscene {level}/{number}: {e}")
                continue
            item = {"level": level, "scene": number, "rom": f"{at:#x}", "ticks": length, "speech": [], "text": []}
            for t, track, op, a, action, _, volume in commands:
                if op == 11 and action == 0:
                    item["speech"].append({"id": a, "tick": t, "track": track, "volume": volume or 255,
                                           "missing": a not in lengths})
                    used.setdefault(a, []).append(f"{level}/{number}")
            for i, raw in enumerate(texts):
                entry = {"index": i, "pages": pages(raw, PAGE_BREAK[rom.build]), "shown": []}
                if not entry["pages"]:
                    continue
                for t, track, op, a, action, style, extra in commands:
                    if op != 7 or a != i:
                        continue
                    if action == 0:
                        cue = {"track": track, "page_ticks": [t], "end": None, "style": style, "extra": extra}
                        cue["speech"] = speech_at(item["speech"], t, lengths)
                        entry["shown"].append(cue)
                    elif entry["shown"]:
                        open_cues = [c for c in entry["shown"] if c["track"] == track] or entry["shown"]
                        if action == 2:
                            open_cues[-1]["page_ticks"].append(t)
                        elif action == 1:
                            open_cues[-1]["end"] = t
                item["text"].append(entry)
            if item["speech"] or item["text"]:
                out.append(item)
    return out, bad, used


def speech_at(cues, tick, lengths):
    """Id of the latest speech file still playing at a tick (small margins), else None."""
    hit = [c for c in cues if not c["missing"] and
           c["tick"] - 15 <= tick <= c["tick"] + lengths[c["id"]] * TICKS + 30]
    return max(hit, key=lambda c: c["tick"])["id"] if hit else None


# -- help and menus -------------------------------------------------------------
def help_text(rom):
    """Context-sensitive hints: one table per language, indexed by level."""
    out, bad = [], []
    for language, at, _ in entries(rom, rom.section(HELP[rom.build])[0], bad):
        for level, where, data in entries(rom, at, bad):
            try:
                table = parse_table(data, 0)
                if table is None or len(table) != 2:
                    raise ValueError("expected a text and a speech list")
                (a, n, _), (b, m, _) = table
                ids = struct.unpack_from(f">{m // 2}H", data, b)
                text = pages(data[a:a + n], PAGE_BREAK[rom.build])
                out.append({"language": language, "level": level, "rom": f"{where:#x}",
                            "pages": [p for p in text if p], "speech": [i for i in ids if i]})
            except (ValueError, struct.error) as e:
                bad.append(f"help {language}/{level}: {e}")
    return out, bad


def menu_text(rom):
    out, bad = [], []
    for language, at, _ in entries(rom, rom.section(MENUS[rom.build])[0], bad):
        for i, where, data in entries(rom, at, bad):
            try:
                out.append({"language": language, "file": MENU_FILES[i], "rom": f"{where:#x}",
                            "strings": strings(data)})
            except (ValueError, IndexError) as e:
                bad.append(f"menu text {language}/{i}: {e}")
    return out, bad


def cheats(menus):
    """The phrases are stored sideways: string n holds letter n of all 32 phrases.

    A few strings in one prototype carry a stray 33rd character."""
    runs = [[]]
    for i, s in enumerate(menus):
        if len(s) in (32, 33) and not re.search("[a-z]", s):
            runs[-1].append(i)
        elif runs[-1]:
            runs.append([])
    rows = max(runs, key=len)
    if len(rows) < 8:
        raise ValueError("cheat phrase block not found")
    return {"first_string": rows[0], "strings": len(rows),
            "phrases": ["".join(menus[i][c] for i in rows).rstrip() for c in range(32)]}


# -- names ----------------------------------------------------------------------
def tasks(rom):
    """Start-point records in game data: name, id and level."""
    data, ram = rom.gdata, rom.info["game_data_ram"]
    stride = 28 if rom.build == "ects" else 20

    def name(at):
        p = struct.unpack_from(">I", data, at)[0]
        if not p:
            return ""
        m = re.compile(rb"[ -~]{3,}\0").match(data, p - ram) if ram <= p < ram + len(data) else None
        return m[0][:-1].decode() if m else None

    def valid(at):
        return (0 <= at <= len(data) - stride and name(at) is not None
                and struct.unpack_from(">H", data, at + 8)[0] < 69 and data[at + 5:at + 7] == b"\0\0"
                and data[at + stride - 8] | data[at + stride - 4] == 0x80)

    target = data.find(b"\0Bank Vault\0") + 1
    at = data.find(struct.pack(">I", ram + target))
    if not target or at < 0 or not valid(at):
        raise ValueError("task table not found")
    while valid(at - stride):
        at -= stride
    out = []
    while valid(at):
        flags, start, level, a, b = data[at + 4], data[at + 7], *struct.unpack_from(">H2B", data, at + 8)
        out.append({"index": len(out), "name": name(at), "id": start, "flags": flags, "level": level,
                    "extra": [a, b]})
        at += stride
    return out


def symbol_names(rom, prefix):
    """Names from a pointer table in the debugger overlay (prototypes only)."""
    data = rom.debugger()
    starts = {m.start() + DEBUGGER_VA for m in re.finditer(rb"(?<=\0)" + prefix.encode() + rb"[A-Z0-9_]+\0", data)}
    runs, run = [], []
    for (p,) in struct.iter_unpack(">I", data[:len(data) & ~3]):
        if p in starts:
            run.append(p - DEBUGGER_VA)
        elif run:
            runs.append(run)
            run = []
    best = max(runs, key=len, default=[])
    return [data[p:data.index(b"\0", p)].decode()[len(prefix):] for p in best]


def script(scenes, levels):
    """Readable dialogue listing."""
    out = []
    for s in scenes:
        name = f" {levels[s['level']]}" if s["level"] < len(levels) else ""
        out.append(f"== level {s['level']}{name}, scene {s['scene']} ({s['rom']})")
        out += [f"   [{c['tick']}] speech {c['id']:03d}{' (no such file)' if c['missing'] else ''}" for c in s["speech"]]
        for t in s["text"]:
            cue = t["shown"][0] if t["shown"] else None
            head = f"tick {cue['page_ticks'][0]}, speech {cue['speech']}" if cue else "never shown"
            out.append(f"-- text {t['index']}: {head}")
            out += [" | ".join(p.split("\n")) for p in t["pages"]]
        out.append("")
    return "\n".join(out)


def extract(rom, out):
    out = Path(out) / "text"
    out.mkdir(parents=True, exist_ok=True)
    counts, bad = {}, []

    def part(name, work):
        """Run one step; a failure is reported and does not stop the others."""
        try:
            value = work()
        except (ValueError, IndexError, struct.error) as e:
            bad.append(f"{name}: {e}")
            return None
        (out / f"{name}.json").write_text(dump(value))
        counts[name] = len(value)
        return value

    def noted(result):
        bad.extend(result[1])
        return result[0]

    lengths, base = {}, rom.section(SPEECH[rom.build])[0]
    for i, (o, s, _) in enumerate(parse_table(rom.data, base)):
        if s:
            try:
                lengths[i] = split_speech(rom.data[base + o:base + o + s])[1]["seconds"]
            except ValueError as e:
                bad.append(f"speech {i}: {e}")

    levels = part("levels", lambda: symbol_names(rom, "D_BACKGROUNDS_")) or []
    if rom.build == "debug":
        part("task_symbols", lambda: symbol_names(rom, "D_TASKS_"))
    part("tasks", lambda: tasks(rom))
    scenes, used = [], {}

    def run_scenes():
        nonlocal scenes, used
        scenes, failed, used = cutscenes(rom, lengths)
        bad.extend(failed)
        return scenes

    part("cutscenes", run_scenes)
    (out / "cutscenes.txt").write_text(script(scenes, levels))
    helps = part("help", lambda: noted(help_text(rom))) or []
    menus = part("menus", lambda: noted(menu_text(rom))) or []
    if menus:
        part("cheats", lambda: cheats(menus[0]["strings"]))
    for h in helps:
        for i in h["speech"]:
            used.setdefault(i, []).append(f"help {h['language']}/{h['level']}")
    part("speech_index", lambda: [{"id": i, "seconds": s, "used_by": used.get(i, [])}
                                  for i, s in lengths.items()])
    counts["dialogue"] = sum(len(s["text"]) for s in scenes)
    counts["cheats"] = 32 if "cheats" in counts else 0
    counts["failed"], counts["errors"] = len(bad), bad
    return counts


if __name__ == "__main__":
    import sys

    from .rom import Rom
    print(json.dumps(extract(Rom(sys.argv[1]), sys.argv[2]), indent=1))
