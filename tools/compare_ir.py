"""Compare matched control, generic and HLE profiles from tools/smoke.py."""
import argparse
import csv
from pathlib import Path
import subprocess
import sys


def measure(folder):
    with (folder / 'profile/profile.csv').open() as stream:
        profile, = csv.DictReader(stream)
    start, end = int(profile['start']), int(profile['end'])
    if start < 0 or end - start != 1200 or any(int(profile[k]) != 1200 for k in ('entries', 'returns')):
        raise SystemExit(f'Incomplete 1,200-frame profile in {folder}')
    with (folder / 'guest.csv').open() as stream:
        frames = [int(r['display_frame']) for r in csv.DictReader(stream)]
    if len(frames) <= end or frames[end] <= frames[start]:
        raise SystemExit(f'Missing guest interval in {folder}')
    with (folder / 'profile/sites.csv').open() as stream:
        cycles = sum(int(r['model']) for r in csv.DictReader(stream))
    if cycles <= 0:
        raise SystemExit(f'Missing ARM9 profile in {folder}')
    return start, cycles / 1200, frames[end] - frames[start]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('control', 'generic', 'hle'):
        parser.add_argument(name, type=Path, help='Replay directory containing guest.csv and profile/')
    args = parser.parse_args()
    runs = {name: measure(folder) for name, folder in vars(args).items()}
    start = runs['hle'][0]
    if any(profile[0] != start for profile in runs.values()):
        parser.error('Profile intervals differ')
    # Refuse comparisons when the guest sampled different input, even if
    # all three runs were scheduled with the same button sequence.
    for folder in (args.control, args.generic):
        command = [sys.executable, str(Path(__file__).with_name('compare_replays.py')),
                   '--fight-screen', '--fight-start', str(start),
                   str(args.hle / 'guest.csv'), str(folder / 'guest.csv')]
        if subprocess.run(command, stdout=subprocess.DEVNULL).returncode:
            raise SystemExit(f'Unmatched replay in {folder}')
    for name, (_, cycles, ticks) in runs.items():
        print(f'{name:8} {cycles:12,.0f} ARM9 cycles/frame   {ticks} refreshes   {1200 * 59.826 / ticks:.2f} FPS')
    base, test, hle = (runs[name][1] for name in ('control', 'generic', 'hle'))
    print(f'Generic cycle change vs control {test/base-1:+.2%}, vs HLE {test/hle-1:+.2%}')
    if base > hle:
        print(f'Share of control-to-HLE cycle gap recovered {(base-test)/(base-hle):.2%}')


if __name__ == '__main__':
    main()
