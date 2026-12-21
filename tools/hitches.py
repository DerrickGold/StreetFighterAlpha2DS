"""Report long gaps in a completed timed tools/smoke.py Arcade replay."""
import argparse
import csv
import sys
from pathlib import Path

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("trace", type=Path, help="path to guest.csv from a timed Arcade run")
parser.add_argument("--minimum", type=int, default=30, help="minimum elapsed DS refreshes")
args = parser.parse_args()
if args.minimum < 1:
    parser.error("--minimum must be positive")

with args.trace.open(newline="") as fp:
    reader = csv.DictReader(fp)
    watches = [key for key in (reader.fieldnames or []) if key.startswith('watch_')]
    if len(watches) not in (6, 7, 14, 15, 16, 17) or 'guest_keys' not in reader.fieldnames:
        parser.error("expected the timed Arcade watch layout in tools/smoke.py")
    transfers, pc, nmis, hits, saved, task = watches[:6]
    previous = next(reader, None)
    if previous is None:
        parser.error("empty trace")
    report = csv.writer(sys.stdout, lineterminator='\n')
    report.writerow(["guest_start", "guest_end", "refreshes", "seconds", "task_before",
                     "task_after", "transfers", "cache_hits", "i_misses", "read_misses"])
    for row in reader:
        def delta(field):
            return int(row[field]) - int(previous[field])

        if delta("counter") != 1 or delta("display_frame") < 0:
            raise SystemExit("discontinuous guest samples at " + row["counter"])
        elapsed = delta("display_frame")
        if elapsed >= args.minimum:
            report.writerow([previous["counter"], row["counter"], elapsed,
                             f"{elapsed / 59.826:.3f}", f"{int(previous[task]):08x}",
                             f"{int(row[task]):08x}", delta(transfers), delta(hits),
                             delta("i_miss"), delta("read_miss")])
        previous = row
