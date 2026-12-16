#!/usr/bin/env python3
"""Replaces Xbox-specific text in the game's string tables inside main.rsb, in place, for the Vita.

The string tables are XML (one per language) stored uncompressed in main.rsb:
    <String id="676">LB</String><!-- LeaderboardDialog::Draw:167 -->
Each edit keeps the file size: the new text may only be shorter or equal, and the difference is padded with spaces
inside the comment that follows the string, so no offsets in the archive change.

Works on your local copy only (game data never goes into a repo or the VPK). Usage:
    python3 rsb_vita_strings.py <main.rsb>          (edits the file; running it again changes nothing)
"""
import re
import sys

# id: (text to replace, Vita text). Applied in every language whose text matches exactly.
EDITS = {
    676: ('LB', 'L'),  # Leaderboards: previous board
    677: ('RB', 'R'),  # Leaderboards: next board
    710: ('LB', 'L'),  # Quest menu: previous page
    711: ('RB', 'R'),  # Quest menu: next page
    974: ('RB', 'R'),  # Zen: options hint
    730: ('RB', 'R'),  # Zen intro: options hint
    662: ('Gamertag', 'Player'),  # Leaderboards / end level: name column
}

PAT = re.compile(rb'<String id="(\d+)">([^<]*)</String>(<!--)([^>]*?)(-->)')


def patch(data: bytearray) -> int:
    changed = 0
    for m in list(PAT.finditer(data)):
        sid = int(m.group(1))
        if sid not in EDITS:
            continue
        old, new = (s.encode('utf-8') for s in EDITS[sid])
        if m.group(2) != old:
            continue
        pad = len(old) - len(new)
        comment = m.group(4) + b' ' * pad
        rep = b'<String id="%d">%s</String><!--%s-->' % (sid, new, comment)
        assert len(rep) == m.end() - m.start()
        data[m.start():m.end()] = rep
        changed += 1
    return changed


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    path = sys.argv[1]
    data = bytearray(open(path, 'rb').read())
    n = patch(data)
    if n:
        open(path, 'r+b').write(data)
    print(f'{path}: {n} strings changed')


if __name__ == '__main__':
    main()
