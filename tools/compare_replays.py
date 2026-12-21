"""Compare two timed DS replays on the same input at every common guest entry."""
import argparse
from pathlib import Path
import csv
import sys

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("baseline", type=argparse.FileType("r"))
parser.add_argument("candidate", type=argparse.FileType("r"))
parser.add_argument("--minimum", type=int, default=30, help="show gaps this long on either run")
parser.add_argument("--fight-screen", action="store_true",
                    help="also compare the ordered changed top images from --profile-fight")
parser.add_argument("--fight-start", type=int, default=3000,
                    help="first guest frame of the 1200-frame display comparison")
parser.add_argument("--display-phase", type=int, choices=(-1,0,1), default=0,
                    help="candidate changed-image offset at the start of the window, for a VBlank phase shift")
parser.add_argument("--display-end-phase", type=int, choices=(-1, 0, 1),
                    help="offset at the final VBlank if it differs from --display-phase")
args = parser.parse_args()
if (args.display_phase or args.display_end_phase is not None) and not args.fight_screen:
    parser.error("display offsets require --fight-screen")
if args.minimum < 1:
    parser.error("--minimum must be positive")


def read(stream):
    rows = csv.DictReader(stream)
    fields = set(rows.fieldnames or [])
    if not {"counter", "display_frame", "wram_fnv64", "model_cycles"} <= fields:
        parser.error(f"missing timed replay fields in {stream.name}")
    return rows


before, after = read(args.baseline), read(args.candidate)
if ('guest_keys' in before.fieldnames) != ('guest_keys' in after.fieldnames):
    parser.error('cannot compare an input replay with an unattended run')

# guest_keys is the requested DS mask. The ARM9 may sample a different
# pad at RtlRunFrame entry when an extended key changes near a refresh.
fields = ['counter', 'guest_keys']
if 'entry_r0' in before.fieldnames and 'entry_r0' in after.fieldnames:
    fields.append('entry_r0')
fields.append('wram_fnv64')

writer = csv.writer(sys.stdout, lineterminator='\n')
writer.writerow(['guest_start', 'guest_end', 'old_refreshes', 'new_refreshes', 'saved_refreshes'])
last = None
total_saved = 0
count = 0
for old, new in zip(before, after):
    for field in fields:
        if old.get(field) != new.get(field):
            name = "sampled pad (entry_r0)" if field == "entry_r0" else field
            raise SystemExit(f"First difference in {name} at guest {count} "
                             f"({old.get(field)} vs {new.get(field)})")
    if int(old['counter']) != count:
        raise SystemExit(f"Missing guest entry {count}")
    for row in (old, new):
        if not row['wram_fnv64'] or int(row['model_cycles']) <= 0:
            raise SystemExit('Expected timed interpreter data with a WRAM hash')
    current = (int(old['display_frame']), int(new['display_frame']))
    if last is not None:
        a, b = current[0] - last[0], current[1] - last[1]
        if min(a, b) < 0:
            raise SystemExit(f"Display counter decreased at guest {count}")
        if max(a, b) >= args.minimum:
            writer.writerow([count-1, count, a, b, a-b])
        total_saved += a-b
    last = current
    count += 1

if count < 2:
    raise SystemExit('Need at least two common entries')
print(f"Matched {count} guest entries through frame {count-1}. "
      f"Saved {total_saved} display refreshes across the common interval.", file=sys.stderr)

if args.fight_screen:
    start, end = args.fight_start, args.fight_start + 1200
    if start < 0:
        parser.error('Use a nonnegative guest frame')

    def images(trace, phase=0, end_phase=0):
        with Path(trace.name).with_name("display.csv").open(newline="") as stream:
            rows = [(int(r["guest_entries"]), r["top_fnv64"]) for r in csv.DictReader(stream)
                    if r["top_changed"] == "1"]
        # A faster guest may cross the same VBlank on the adjacent entry.
        # Shift the complete sequence only on explicit request. Never trim
        # individual frames or change the input and WRAM comparison above.
        inside = [i for i, (k, _) in enumerate(rows) if start <= k <= end]
        if not inside:
            return []
        lo, hi = inside[0] + phase, inside[-1] + end_phase
        if lo < 0 or hi < lo or hi >= len(rows) or rows[lo][0] < start-1 or rows[hi][0] > end+1:
            raise SystemExit('Incomplete display capture for requested phase')
        return [value for _, value in rows[lo:hi+1]]

    end_phase = args.display_phase if args.display_end_phase is None else args.display_end_phase
    a, b = images(args.baseline), images(args.candidate, args.display_phase, end_phase)
    if args.display_phase or end_phase:
        print(f"Candidate image offsets at start/end {args.display_phase:+d}/{end_phase:+d}", file=sys.stderr)
    if count <= end or not a or not b:
        raise SystemExit('Incomplete fight or display capture')
    if a != b:
        first = next((i for i, (x, y) in enumerate(zip(a, b)) if x != y), min(len(a), len(b)))
        raise SystemExit(f"Changed image sequence diverged at index {first} ({len(a)} vs {len(b)} images)")
    print(f"Matched {len(a)} changed top-screen images in order", file=sys.stderr)
