"""Generate deterministic one-player button sequences for additional Arcade runs."""
from pathlib import Path
import csv

out = Path(__file__).resolve().parents[1] / 'build/replays'
out.mkdir(parents=True, exist_ok=True)
cases = [
    ('ken', [16]*4, [1, 1024, 512]),
    ('chun-li', [16]*2, [2, 1024, 256]),
    ('charlie', [128]*2, [1, 512, 256]),
    ('ryu', [], [512, 256]),
]
# Navigate from the initial top-left portrait. The bottom row is centered.
# Reuse the same short attack pattern for all other visible roster slots.
for row in range(4):
    for col in (range(1, 4) if row == 3 else range(5)):
        if (row, col) not in {(0, 0), (0, 2), (0, 4), (2, 0)}:
            cases.append((f'grid{row}{col}', [16]*col + [128]*row, [1, 1024, 512]))

for name, directions, attacks in cases:
    with (out / (name + '.csv')).open('w', newline='') as fp:
        writer = csv.writer(fp, lineterminator='\n')
        writer.writerow(('boundary', 'keys'))

        def tap(frame, button, duration=6):
            writer.writerow((frame, button))
            writer.writerow((frame + duration, 0))

        for frame in (1390, 1490, 1600):
            tap(frame, 8)
        if name == 'ryu':
            tap(1720, 1, 7)
        for index, key in enumerate(directions):
            tap(1790 + index * 14, key, 5)
        tap(2020, 1, 7)
        tap(2150, 1, 7)
        tap(2270, 8, 7)
        stop = 5100 if name.startswith('grid') else 8250
        for frame in range(2900, stop, 17):
            direction = 128 if frame // 80 % 4 == 1 else 16
            writer.writerow((frame, direction | attacks[frame // 17 % len(attacks)]))
            if frame + 6 < stop:
                writer.writerow((frame + 6, direction))
        writer.writerow((stop, 0))

# Start through the title, mash DS B through Arcade selection and the map,
# then play the default matchup with movement and alternating attacks.
with (out / 'arcade-b.csv').open('w', newline='') as stream:
    writer = csv.writer(stream)
    writer.writerow(('boundary', 'keys'))

    def press(t, mask):
        writer.writerow((t, mask))
        writer.writerow((t + 5, 0))

    for t in (1390, 1490, 1600):
        press(t, 8)
    for t in range(1640, 2800, 12):
        press(t, 2)
    for t in range(2800, 5100, 17):
        press(t, (16 if t // 100 % 3 else 128) | (2, 1, 1024, 512)[t // 17 % 4])
