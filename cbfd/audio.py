"""Speech (MP3), sound banks (libultra VADPCM) and sequences (compact MIDI). See docs/audio.md."""
import json
import re
import struct
from pathlib import Path

import numpy as np

from .rom import inflate, parse_table

SPEECH = {"us": 22, "eu": 22, "debug": 22, "ects": 23}
BANKS = {"us": 23, "eu": 23, "debug": 23, "ects": 24}
KBPS = {1: (0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320),
        2: (0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160)}


def dump(value):
    """Indented JSON with lists of numbers kept on one line."""
    text = json.dumps(value, indent=1)
    return re.sub(r"\[[-\d,.\s]*\]", lambda m: " ".join(m[0].split()), text) + "\n"


def u32(data, at, n=1):
    return struct.unpack_from(f">{n}I", data, at)


# -- speech ---------------------------------------------------------------------
def frame_header(data, pos):
    """(frame bytes, sample rate, kbps, channels, samples) or None if there is no Layer III header."""
    if pos + 4 > len(data) or data[pos] != 0xFF or data[pos + 1] & 0xE6 != 0xE2:
        return None
    b, c, d = data[pos + 1:pos + 4]
    version, index = b >> 3 & 3, c >> 2 & 3
    if version == 1 or index == 3 or not 0 < c >> 4 < 15:
        return None
    rate = (44100, 48000, 32000)[index] >> {3: 0, 2: 1, 0: 2}[version]
    kbps, n = KBPS[1 if version == 3 else 2][c >> 4], 1152 if version == 3 else 576
    return n // 8 * kbps * 1000 // rate + (c >> 1 & 1), rate, kbps, 1 if d >> 6 == 3 else 2, n


def split_speech(data):
    """Separate the MP3 frames from the lip-sync records between them.

    Returns (mp3 bytes, info). Raises ValueError if the frame chain cannot be followed."""
    pos = frames = 0
    mp3, lips, seen, kbps = bytearray(), [], set(), {}
    while True:
        head = frame_header(data, pos)
        if head:
            if pos + head[0] > len(data):
                break
            mp3 += data[pos:pos + head[0]]
            pos += head[0]
            frames += 1
            seen.add((head[1], head[3], head[4]))
            kbps[head[2]] = kbps.get(head[2], 0) + 1
        elif data[pos:pos + 2] == b"L:":
            at, v = pos + 4, 0
            while at < len(data):
                v = v << 7 | data[at] & 0x7F
                at += 1
                if not data[at - 1] & 0x80:
                    break
            # Always five 7-bit groups; the fifth has no continuation bit and is zero.
            lips.append([frames, data[pos + 2], data[pos + 3], v >> 7])
            if at - pos != 9 or data[pos + 2] not in (1, 2) or v & 0x7F:
                raise ValueError(f"odd lip-sync record at {pos:#x}")
            pos = at
        else:
            break
    if not frames or len(seen) != 1:
        raise ValueError("no MP3 frames" if not frames else "sample rate changes within the file")
    rate, channels, n = seen.pop()
    tail = data[pos:]
    # Shorter than any run of frames: encoder leftovers, word-swapped, sometimes after an ID3v1 tag.
    if len(tail) >= 1500:
        raise ValueError(f"{len(tail)} unexplained bytes after frame {frames}")
    return bytes(mp3), {"frames": frames, "sample_rate": rate, "channels": channels,
                        "frames_per_kbps": kbps, "seconds": round(frames * n / rate, 3),
                        "trailing_bytes": len(tail), "id3v1": tail[:3] == b"TAG",
                        "lipsync": [[f * n, *rest] for f, *rest in lips]}


def speech(rom, out):
    base, _, _ = rom.section(SPEECH[rom.build])
    entries, bad = [], []
    out.mkdir(parents=True, exist_ok=True)
    table = parse_table(rom.data, base)
    for i, (off, size, _) in enumerate(table):
        if not size:
            continue
        data = rom.data[base + off:base + off + size]
        entry = {"id": i, "rom": f"{base + off:#x}", "size": size}
        try:
            data, info = split_speech(data)
            entry.update(info)
        except ValueError as e:
            entry["error"] = str(e)
            bad.append(f"speech {i}: {e}")
        (out / f"{i:03d}.{'bin' if 'error' in entry else 'mp3'}").write_bytes(data)
        entries.append(entry)
    empty = [i for i, e in enumerate(table) if not e[1]]
    (out / "index.json").write_text(dump({"empty": empty, "files": entries}))
    return len(entries) - len(bad), bad


# -- sound bank -----------------------------------------------------------------
class Bank:
    """Bank index, sound records (ctl), samples (tbl) and sequence file of one ROM."""

    def __init__(self, rom):
        base, _, _ = rom.section(BANKS[rom.build])
        self.parts = [(base + o, s) for o, s, _ in parse_table(rom.data, base)]
        self.index = inflate(rom.data, self.parts[0][0])[0]
        self.ctl, self.tbl, self.seq = (rom.data[a:a + s] for a, s in self.parts[1:4])
        magic, _, bank = struct.unpack_from(">2HI", self.index)
        if magic != 0x4231:
            raise ValueError("sound bank magic is not B1")
        count, _, self.rate, _ = struct.unpack_from(">2HII", self.index, bank)
        first, *packed = u32(self.index, bank + 12, count)
        # Instrument 0 (sound effects) is in the index; the others are records in the ctl part.
        n = struct.unpack_from(">H", self.index, first + 14)[0]
        self.effects = [(w >> 8) * 8 for w in u32(self.index, first + 16, n)]
        self.instruments = {i: (w >> 8) * 8 for i, w in enumerate(packed, 1)}

    def sound(self, at, base):
        """Parse an ALSound whose offsets are relative to base."""
        env, keys, wav = u32(self.ctl, at, 3)
        pan, volume, flags = struct.unpack_from(">3B", self.ctl, at + 12)
        attack, decay, release, av, dv = struct.unpack_from(">3i2B", self.ctl, base + env)
        keymap = struct.unpack_from(">5Bb", self.ctl, base + keys)
        start, size, kind, _, _, loop, book = struct.unpack_from(">2I2BH2I", self.ctl, base + wav)
        s = {"pan": pan, "volume": volume, "flags": flags, "tbl": start, "size": size,
             "format": ("vadpcm", "raw16")[kind],
             "envelope": {"attack_us": attack, "decay_us": decay, "release_us": release,
                          "attack_volume": av, "decay_volume": dv},
             "keymap": dict(zip(("vel_min", "vel_max", "key_min", "key_max", "key_base", "detune"), keymap))}
        if start + size > len(self.tbl):
            raise ValueError("sample lies outside the tbl part")
        if loop:
            a, b, n = u32(self.ctl, base + loop, 3)
            s["loop"] = {"start": a, "end": b, "count": -1 if n == 0xFFFFFFFF else n}
            if kind == 0:
                s["_state"] = struct.unpack_from(">16h", self.ctl, base + loop + 12)
        if kind == 0:
            order, npred = u32(self.ctl, base + book, 2)
            if order != 2 or not 0 < npred <= 16:
                raise ValueError(f"codebook order {order}, {npred} predictors")
            s["_book"] = np.frombuffer(self.ctl, ">i2", npred * 16, base + book + 8).reshape(npred, 2, 8)
        return s

    def instrument(self, at):
        volume, pan, priority, flags, *mod = struct.unpack_from(">12B", self.ctl, at)
        bend, n = struct.unpack_from(">hH", self.ctl, at + 12)
        head = {"volume": volume, "pan": pan, "priority": priority, "flags": flags,
                "tremolo": mod[:4], "vibrato": mod[4:], "bend_cents": bend}
        return head, u32(self.ctl, at + 16, n)


def decode_vadpcm(tbl, sounds):
    """Decode many (start, size, codebook) at once; returns a list of int16 arrays, 16 per 9 bytes."""
    if not sounds:
        return []
    frames = np.array([size // 9 for _, size, _ in sounds])
    order = np.argsort(-frames, kind="stable")
    left, start = frames[order], np.array([s[0] for s in sounds])[order]
    # One 10x8 matrix per predictor: two history samples and eight residuals to eight outputs.
    m = np.zeros((len(sounds), 16, 10, 8), np.int64)
    for i, j in enumerate(order):
        book = sounds[j][2].astype(np.int64)
        m[i, :len(book), :2] = book
        for k in range(8):
            m[i, :len(book), 2 + k, k] = 2048
            m[i, :len(book), 2 + k, k + 1:] = book[:, 1, :7 - k]
    data = np.frombuffer(tbl, np.uint8)
    out = np.zeros((left.sum(), 16), np.int16)
    first = np.concatenate(([0], np.cumsum(left)[:-1]))
    history = np.zeros((len(sounds), 2), np.int64)
    active = np.searchsorted(-left, -np.arange(left[0]), side="left")
    for t, n in enumerate(active):
        f = data[(start[:n] + 9 * t)[:, None] + np.arange(9)]
        nib = np.stack((f[:, 1:] >> 4, f[:, 1:] & 15), 2).reshape(n, 16).astype(np.int64)
        res = ((nib ^ 8) - 8) << (f[:, :1] >> 4).astype(np.int64)
        mat = m[np.arange(n), f[:, 0] & 15]
        for h in (0, 8):
            x = np.concatenate((history[:n], res[:, h:h + 8]), 1)
            y = np.clip(np.einsum("nk,nkj->nj", x, mat) >> 11, -32768, 32767)
            out[first[:n] + t, h:h + 8] = y
            history[:n] = y[:, 6:]
    result = [None] * len(sounds)
    for i, j in enumerate(order):
        result[j] = out[first[i]:first[i] + left[i]].reshape(-1)
    return result


def write_wav(path, pcm, rate, key=60, detune=0, loop=None):
    data = pcm.astype("<i2").tobytes()
    chunks = [(b"fmt ", struct.pack("<2H2I2H", 1, 1, rate, rate * 2, 2, 16)), (b"data", data)]
    if loop:
        # smpl wants an unsigned fraction above the root key and an inclusive loop end.
        cents = -detune
        root, frac = key + cents // 100, cents % 100
        chunks.append((b"smpl", struct.pack("<15I", 0, 0, 1000000000 // rate, max(root, 0), frac * 2 ** 32 // 100,
                                            0, 0, 1, 0, 0, 0, loop["start"], loop["end"] - 1, 0,
                                            max(loop["count"], 0))))
    body = b"".join(k + struct.pack("<I", len(d)) + d for k, d in chunks)
    path.write_bytes(b"RIFF" + struct.pack("<I", 4 + len(body)) + b"WAVE" + body)


def sounds(rom, bank, out):
    """All effects and instrument samples to WAV, with one JSON index."""
    todo, bad, warn, index = [], [], [], {"effects": [], "instruments": []}
    for i, at in enumerate(bank.effects):
        try:
            s = bank.sound(at, at)
        except (ValueError, struct.error, IndexError) as e:
            bad.append(f"effect {i}: {e}")
            continue
        k = s["keymap"]
        s["sample_rate"] = round(bank.rate * 2 ** ((k["key_base"] * 100 + k["detune"] - 6000) / 1200))
        s = {"id": i, "file": f"effects/{i:04d}.wav", "ctl": f"{at:#x}", **s}
        index["effects"].append(s)
        todo.append(s)
    for i, at in bank.instruments.items():
        try:
            head, offsets = bank.instrument(at)
        except struct.error as e:
            bad.append(f"instrument {i}: {e}")
            continue
        entry = {"id": i, "ctl": f"{at:#x}", **head, "sounds": []}
        index["instruments"].append(entry)
        for j, o in enumerate(offsets):
            try:
                s = bank.sound(at + o, at)
            except (ValueError, struct.error, IndexError) as e:
                bad.append(f"instrument {i} sound {j}: {e}")
                continue
            s = {"file": f"instruments/{i:03d}_{j:02d}.wav", **s, "sample_rate": bank.rate}
            entry["sounds"].append(s)
            todo.append(s)
    unique = {}
    for s in todo:
        s["_key"] = s["tbl"], s["size"], s["_book"].tobytes() if "_book" in s else b""
        unique[s["_key"]] = s
    packed = {k: s for k, s in unique.items() if s["format"] == "vadpcm"}
    pcm = dict(zip(packed, decode_vadpcm(bank.tbl, [(*k[:2], s["_book"]) for k, s in packed.items()])))
    for d in ("effects", "instruments"):
        (out / d).mkdir(parents=True, exist_ok=True)
    done = 0
    for s in todo:
        data = pcm.get(s.pop("_key"))
        if data is None:
            data = np.frombuffer(bank.tbl, ">i2", s["size"] // 2, s["tbl"])
        s.pop("_book", None)
        state, loop = s.pop("_state", None), s.get("loop")
        s["samples"], s["rom"] = len(data), f"{bank.parts[2][0] + s['tbl']:#x}"
        k = s["keymap"]
        problem = None
        if not len(data):
            problem = "no samples"
        elif loop and not 0 <= loop["start"] < len(data) >= loop["end"]:
            warn.append(f"{s['file']}: loop {loop['start']}-{loop['end']} runs past {len(data)} samples")
            loop = {**loop, "end": len(data)} if loop["start"] < len(data) else None
        elif state:
            # The stored state is the decoded frame holding the loop start, so it proves the decoder.
            frame = data[loop["start"] // 16 * 16:][:16].astype(int)
            s["loop"]["state_error"] = int(max(abs(frame - state)))
            if s["loop"]["state_error"] > 2:
                problem = "decoded samples differ from the stored loop state"
        if problem:
            s["error"] = problem
            bad.append(f"{s['file']}: {problem}")
            loop = None
        effect = s["file"].startswith("effects")
        write_wav(out / s["file"], data, s["sample_rate"], 60 if effect else k["key_base"],
                  0 if effect else k["detune"], loop)
        done += not problem
    (out / "bank.json").write_text(dump(index))
    return done, bad, warn


# -- sequences ------------------------------------------------------------------
class Track:
    """Byte reader for one compact-MIDI track, expanding FE back references."""

    def __init__(self, data, pos):
        self.data, self.pos, self.copy, self.left = data, pos, 0, 0

    def byte(self):
        if self.left:
            self.left -= 1
            self.copy += 1
            return self.data[self.copy - 1]
        b = self.data[self.pos]
        self.pos += 1
        if b == 0xFE:
            b = self.data[self.pos]
            self.pos += 1
            if b != 0xFE:
                back = b << 8 | self.data[self.pos]
                self.left = self.data[self.pos + 1] - 1
                self.pos += 2
                self.copy = self.pos - 4 - back
                if self.copy < 0:
                    raise ValueError("back reference before the start of the sequence")
                b = self.data[self.copy]
                self.copy += 1
        return b

    def varlen(self):
        v = 0
        while True:
            b = self.byte()
            v = v << 7 | b & 0x7F
            if not b & 0x80:
                return v


def parse_track(data, pos, loops):
    """Return [(tick, order, message)] and the highest offset read. Finite loops are unrolled."""
    t, events, tick, status, counts = Track(data, pos), [], 0, 0, {}
    while True:
        if len(events) > 500000:
            raise ValueError("track does not end")
        tick += t.varlen()
        b = t.byte()
        if b == 0xFF:
            kind = t.byte()
            if kind == 0x51:
                events.append((tick, 1, b"\xff\x51\x03" + bytes(t.byte() for _ in range(3))))
            elif kind == 0x2F:
                events.append((tick, 9, b"\xff\x2f\x00"))
                return events, t.pos
            elif kind == 0x2E:
                n, _ = t.byte(), t.byte()
                events.append((tick, 1, b"\xff\x06\x09loopStart"))
            elif kind == 0x2D:
                at, count = t.pos, t.data[t.pos]
                t.pos += 6
                back = u32(data, at + 2)[0]
                if not 0 < back <= t.pos:
                    # Seen only straight after an endless loop, so it is never reached.
                    if not loops or loops[-1] != 0xFF:
                        raise ValueError(f"loop end at {at:#x} has a bad offset")
                    status = 0
                    continue
                left = counts.get(at, count)
                loops.append(count)
                if count in (0, 0xFF):
                    events.append((tick, 1, b"\xff\x06\x07loopEnd"))
                elif left:
                    counts[at] = left - 1
                    t.pos -= back
                else:
                    del counts[at]
            else:
                raise ValueError(f"meta event {kind:#x} at {t.pos:#x}")
            status = 0
            continue
        if b & 0x80:
            status, b = b, t.byte()
        op, channel = status & 0xF0, status & 15
        if op == 0x90:
            velocity, length = t.byte(), t.varlen()
            events.append((tick, 2, bytes((status, b, velocity))))
            events.append((tick + length, 0, bytes((0x80 | channel, b, 64))))
        elif op in (0xA0, 0xB0, 0xE0):
            events.append((tick, 1, bytes((status, b, t.byte()))))
        elif op in (0xC0, 0xD0):
            events.append((tick, 1, bytes((status, b))))
        else:
            raise ValueError(f"status {status:#x} at {t.pos:#x}")


def varlen(v):
    out = [v & 0x7F]
    while v := v >> 7:
        out.append(v & 0x7F | 0x80)
    return bytes(reversed(out))


def to_midi(data):
    """Compact MIDI to a format 1 Standard MIDI File. Returns (bytes, summary)."""
    *tracks, division = u32(data, 0, 17)
    if min(p for p in (*tracks, 1 << 32) if p) != 0x44:
        raise ValueError("no compact-MIDI header")
    chunks, loops, notes, ticks, used, end = [], [], 0, 0, [], 0
    for number, p in enumerate(tracks):
        if not p:
            continue
        events, stop = parse_track(data, p, loops)
        end = max(end, stop)
        used.append(number)
        last = max(e[0] for e in events)
        ticks = max(ticks, last)
        notes += sum(e[2][0] >> 4 == 9 for e in events)
        # Note-offs may fall after the end-of-track event, so that one goes last.
        events = sorted((e for e in events if e[1] != 9), key=lambda e: e[:2]) + [(last, 9, b"\xff\x2f\x00")]
        body, now = b"", 0
        for tick, _, message in events:
            body += varlen(tick - now) + message
            now = tick
        chunks.append(b"MTrk" + struct.pack(">I", len(body)) + body)
    head = b"MThd" + struct.pack(">I3H", 6, 1, len(chunks), division)
    return head + b"".join(chunks), {"division": division, "tracks": used, "notes": notes, "ticks": ticks,
                                     "loops": loops, "read_to": end}


def sequences(rom, bank, out):
    out.mkdir(parents=True, exist_ok=True)
    magic, count = struct.unpack_from(">2H", bank.seq)
    if magic != 0x5331:
        raise ValueError("sequence file magic is not S1")
    index, bad = [], []
    for i in range(count):
        off, size = u32(bank.seq, 4 + 8 * i, 2)
        entry = {"id": i, "rom": f"{bank.parts[3][0] + off:#x}", "size": size}
        data = bank.seq[off:off + size]
        try:
            midi, info = to_midi(data)
            if not size - 4 < info.pop("read_to") <= size:
                raise ValueError("tracks do not fill the sequence")
            (out / f"{i:03d}.mid").write_bytes(midi)
            entry.update(info)
        except (ValueError, IndexError, struct.error) as e:
            entry["error"] = str(e)
            bad.append(f"sequence {i}: {e}")
            (out / f"{i:03d}.bin").write_bytes(data)
        index.append(entry)
    (out / "index.json").write_text(dump(index))
    return count - len(bad), bad


def extract(rom, out):
    out = Path(out) / "audio"
    n_speech, bad = speech(rom, out / "speech")
    warn = []
    counts = {"speech": n_speech, "sounds": 0, "sequences": 0}
    try:
        bank = Bank(rom)
        counts["sounds"], more, warn = sounds(rom, bank, out / "sounds")
        bad += more
        counts["sequences"], more = sequences(rom, bank, out / "sequences")
        bad += more
    except (ValueError, struct.error) as e:
        bad.append(f"sound bank: {e}")
    counts.update(failed=len(bad), errors=bad, warnings=warn)
    return counts


if __name__ == "__main__":
    import sys

    from .rom import Rom
    print(json.dumps(extract(Rom(sys.argv[1]), sys.argv[2]), indent=1))
