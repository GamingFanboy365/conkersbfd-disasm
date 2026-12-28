#!/usr/bin/env python3
"""Convert wiki/github/*.md to MediaWiki markup in wiki/mediawiki/. Needs pandoc.

The Markdown pages are the source. Links to other pages are written [Text](Page-Name.md), or
[Text](Page-Name.md#section). A "Categories: A, B" line at the end becomes category links.
"""
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SRC, OUT = ROOT / "wiki" / "github", ROOT / "wiki" / "mediawiki"
DOCS = "https://github.com/GamingFanboy365/conkersbfd-disasm/blob/main/docs/"
LINK = re.compile(r"\[([^\]]+)\]\(([^)\s]+?)\.md(#[^)]*)?\)")


def heading_slugs(path):
    """{GitHub anchor: heading text}, since MediaWiki anchors keep the heading's own case."""
    return {re.sub(r"[^\w\- ]", "", h.lower()).replace(" ", "-"): h.strip()
            for h in re.findall(r"^##+ (.+)$", path.read_text(), re.M)}


def convert(path, titles, problems):
    text = path.read_text()
    title = titles[path.stem]
    text = re.sub(r"\A# .*\n+", "", text)
    cats = re.search(r"^Categories: (.+)$", text, re.M)
    text = re.sub(r"^Categories: .+$", "", text, flags=re.M)
    links = []

    def link(m):
        label, target, anchor = m[1], m[2], m[3] or ""
        if target.startswith("../../docs/"):
            if not (path.parent / f"{target}.md").exists():
                problems.append(f"{path.name}: missing {target}.md")
            return f"[{label}]({DOCS}{target[11:]}.md{anchor})"
        if target not in titles:
            problems.append(f"{path.name}: link to missing page {target}")
        page = titles.get(target, target.replace("-", " "))
        if anchor:
            heads = heading_slugs(SRC / f"{target}.md") if target in titles else {}
            if anchor[1:] not in heads:
                problems.append(f"{path.name}: no section {anchor} in {target}")
            anchor = "#" + heads.get(anchor[1:], anchor[1:])
        links.append(f"[[{page}{anchor}]]" if label == page and not anchor else f"[[{page}{anchor}|{label}]]")
        return f"XWIKILINK{len(links) - 1}X"

    r = subprocess.run(["pandoc", "-f", "gfm", "-t", "mediawiki", "--wrap=none"],
                       input=LINK.sub(link, text), capture_output=True, text=True, check=True)
    body = re.sub(r'<span id="[^"]*"></span>\n', "", r.stdout)
    body = re.sub(r"XWIKILINK(\d+)X", lambda m: links[int(m[1])], body).strip()
    tail = "".join(f"[[Category:{c.strip()}]]\n" for c in cats[1].split(",")) if cats else ""
    return f"<!-- Generated from wiki/github/{path.name}. Page title: {title} -->\n{body}\n" + (f"\n{tail}" if tail else "")


def main():
    pages = sorted(p for p in SRC.glob("*.md") if not p.name.startswith("_"))
    titles, problems = {}, []
    for p in pages:
        m = re.match(r"# (.+)", p.read_text())
        if not m:
            sys.exit(f"{p.name}: first line must be the '# Title'")
        titles[p.stem] = m[1].strip()
    OUT.mkdir(parents=True, exist_ok=True)
    made = {f"{p.stem.replace('-', '_')}.wiki": convert(p, titles, problems) for p in pages}
    for old in OUT.glob("*.wiki"):
        if old.name not in made:
            old.unlink()
    for name, text in made.items():
        (OUT / name).write_text(text)
    print(f"{len(made)} pages converted")
    for p in problems:
        print("  " + p)
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
