"""Run the private test build in the stock timed interpreter."""
from pathlib import Path
import argparse
import csv
import os
import subprocess

ROOT = Path(__file__).resolve().parents[1]
# Player one ID at $07A2 in the first live round, in game order.
ROSTER = ("ryu", "ken", "akuma", "charlie", "chun-li", "adon", "katana", "guy",
          "birdie", "rose", "m-bison", "sagat", "dan", "sakura", "rolento",
          "dhalsim", "zangief", "gen")
parser = argparse.ArgumentParser()
parser.add_argument('--runner', type=Path, default=ROOT.parent/'melonDS-bigram/build-core/melonds-stock')
parser.add_argument('--frames', type=int)
parser.add_argument('--profile-fight', action='store_true',
                    help='profile both processors over 1200 live frames and record top-screen hashes')
parser.add_argument('--check-resident', action='store_true',
                    help='require all fight graphics from RAM or resident poses in the timed window')
parser.add_argument('--fight-start', type=int, default=3000,
                    help='first guest frame of the timing sample')
parser.add_argument('--rounds', action='store_true', help='require a KO, new round setup and live combat')
parser.add_argument('--results', action='store_true', help='also require the Continue screen')
parser.add_argument('--rematch', action='store_true', help='accept Continue and require another live fight')
parser.add_argument('--minimum', type=int, default=3200)
parser.add_argument('--keys', type=Path, default=None)
parser.add_argument('--fighter', choices=ROSTER, help="check the selected fighter during combat")
parser.add_argument('--idle', action='store_true')
parser.add_argument('--idle-regression', action='store_true',
                    help='require resumed demo playback and fresh transfers past the old SPC restart stall')
parser.add_argument('--out', type=Path, default=ROOT/'build/smoke')
args = parser.parse_args()
start_guest = args.fight_start
if start_guest < 0:
    parser.error('Use a nonnegative guest frame')
end_guest = start_guest + 1200
if args.idle_regression:
    args.idle = True
    args.minimum = max(args.minimum, 16000)
    if args.frames is None:
        args.frames = 22000
if args.check_resident and not args.profile_fight:
    parser.error('--check-resident needs --profile-fight')
if args.profile_fight and args.idle:
    parser.error('The fight profile requires Arcade input')
if args.keys is None:
    args.keys = ROOT/'tests'/('continue.csv' if args.rematch else 'arcade.csv')
if args.rematch:
    args.results = True
    if args.frames is None:
        args.frames = 20900
if args.results:
    args.rounds = True
if args.idle and (args.rounds or args.fighter):
    parser.error('Use an Arcade replay for combat checks')
if args.frames is None:
    args.frames = 16500 if args.results else 10500 if args.rounds else 7000
out = args.out.resolve()
out.mkdir(parents=True, exist_ok=True)
game = ROOT/'build/game'
nm = Path(os.getenv('WONDERFUL_TOOLCHAIN', '/opt/wonderful'))/'toolchain/gcc-arm-none-eabi/bin/arm-none-eabi-nm'
if not (ROOT/'build/private/test.nds').exists() or (ROOT/'build/private/test.nds').stat().st_mtime_ns < (game/'game.elf').stat().st_mtime_ns:
    raise SystemExit('Rebuild with EMBED_ROM=1 to match the ARM9 symbols')
symbols = {}
for line in subprocess.check_output([nm, '-n', game/'game.elf'], text=True).splitlines():
    fields = line.split()
    if len(fields) == 3:
        symbols[fields[2]] = '0x'+fields[0]
cmd = [args.runner.resolve(), ROOT/'build/private/test.nds', '--ram', '0', '--no-jit', '--headless', '--fast',
       '--arm9-cache', 'timed', '--frames', str(args.frames), '--shot', out/'end.png',
       '--guest-csv', out/'guest.csv', '--guest-frame-pc', symbols['RtlRunFrame'],
       '--guest-wram', symbols['g_ram'], '--cache-counter', symbols['g_sfa2_frame']]
for name in ('g_sdd1_transfers', 'g_sfa2_last_pc', 'g_sfa2_nmis', 'g_sdd1_hits', 'g_sdd1_saved'):
    cmd.extend(['--guest-watch', symbols[name]])
state = int(symbols['g_ram'], 16) + 0xc8
cmd.extend(['--guest-watch', hex(state)])
if args.idle_regression:
    for name in ('g_upload_bytes', 'g_upload_retries', 'g_sfa2_failure'):
        cmd.extend(['--guest-watch', symbols[name]])
if args.fighter:
    player = int(symbols['g_ram'], 16) + 0x7a0
    cmd.extend(['--guest-watch', hex(player)])
pack_watch = ('g_pack_hits', 'g_pack_bytes', 'g_pack_misses', 'g_pack_errors')
if all(name in symbols for name in pack_watch):
    for name in pack_watch:
        cmd.extend(['--guest-watch', symbols[name]])
pose_watch = ('g_pose_pair', 'g_pose_bytes', 'g_pose_hits', 'g_pose_lz')
if all(name in symbols for name in pose_watch):
    for name in pose_watch:
        cmd.extend(['--guest-watch', symbols[name]])
if args.profile_fight:
    if 'g_upload_bytes' in symbols:
        cmd.extend(['--guest-watch', symbols['g_upload_bytes']])
    pages = int(symbols['g_snesds_rom_shadow_stats'], 16) + 8
    cmd.extend(['--guest-watch', hex(pages), '--guest-watch', symbols['g_packed_ir_loads']])
if not args.idle:
    cmd.extend(['--guest-keys', args.keys.resolve()])
if args.profile_fight:
    profile = out/'profile'
    if profile.exists():
        parser.error('Use a fresh --out directory for each profile')
    with (out/'symbols.txt').open('w') as file:
        subprocess.run([nm, '-n', '-S', game/'game.elf'], stdout=file, check=True)
    cmd.extend(['--display-csv', out/'display.csv', '--arm9-profile', profile,
                '--profile-window', f'{start_guest}:{end_guest}', '--profile-arm7'])
result = subprocess.run(cmd, cwd=out, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                        text=True, timeout=max(240, args.frames // 35))
(out/'run.log').write_text(result.stdout)
if (result.returncode or 'main RAM 4 MB (mask 003FFFFF), JIT off' not in result.stdout
        or '[arm9-cache timed]' not in result.stdout):
    raise SystemExit(result.stdout[-1000:])
with (out/'guest.csv').open() as trace:
    rows = list(csv.DictReader(trace))
if not rows:
    raise SystemExit('No guest entries')
last = rows[-1]
def watch(symbol):
    return int(last['watch_'+symbols[symbol][2:].lower()])
if args.idle_regression:
    # A healthy start may need zero retries. Check the result, including
    # another upload and actual work in a subsequent CPU fight.
    def at(row, name):
        return int(row['watch_'+symbols[name][2:].lower()])
    before = next((r for r in rows if int(r['counter']) == 12152), None)
    if before is None or watch('g_sfa2_failure'):
        raise SystemExit('Missing restart boundary or guest failure in attract mode')
    active = [r for r in rows if int(r['counter']) > 12152
              and int(r[f'watch_{state:08x}']) == 0x02040402
              and at(r, 'g_upload_bytes') > at(before, 'g_upload_bytes')]
    if len(active) < 100 or at(active[-1], 'g_sdd1_transfers') <= at(active[0], 'g_sdd1_transfers'):
        raise SystemExit('No sustained CPU fight after the SPC restart')
    print(f"Attract mode resumed for {len(active)} fight frames, {watch('g_upload_retries')} upload retries")
if not args.idle:
    # Arcade task in live round state. A changing frame counter alone
    # also occurs when the game is stuck at a transition.
    active = [row for row in rows if int(row[f'watch_{state:08x}']) == 0x02040402]
    if len(active) < 1000:
        raise SystemExit('Did not see 1000 active fight frames')
    if args.fighter:
        fighter = (int(active[0][f'watch_{player:08x}']) >> 16) & 255
        if fighter != ROSTER.index(args.fighter):
            raise SystemExit(f'Expected {args.fighter}, got player ID {fighter}')
        print(f'First round with {args.fighter}')
    print(f"{len(active)} active fight frames")
    if args.rounds:
        # C8-CB are the four levels of the Arcade task's dispatch state.
        # Require the transition itself. The KO pose can animate forever.
        path = [0x02040402, 0x04040402, 0x06040402, 0x00040402, 0x02040402]
        if args.results:
            path.extend([0x04040402, 0x06040402, 0x02060602])
        if args.rematch:
            path.extend([0x02080602, 0x00040402, 0x02040402])
        passed = []
        for row in rows:
            if int(row[f'watch_{state:08x}']) == path[len(passed)]:
                passed.append(int(row['counter']))
                if len(passed) == len(path):
                    break
        if len(passed) < len(path):
            raise SystemExit(f'Missing Arcade state {path[len(passed)]:08x} after {passed}')
        for index in ([4, 10] if args.rematch else [4]):
            start = passed[index]
            stop = passed[index + 1] if index + 1 < len(passed) else int(last['counter']) + 1
            if sum(start <= int(r['counter']) < stop for r in active) < 100:
                raise SystemExit(f'Less than 100 live frames after milestone at {start}')
        print(f'Arcade milestones at guest frames {passed}')
    interval = [r for r in active if start_guest <= int(r['counter']) <= end_guest]
    if args.profile_fight and len(interval) != 1201:
        raise SystemExit('Incomplete live fight window')
    if len(interval) == 1201:
        if args.profile_fight:
            # Separate setup from live play. C8-CB first reaches $0402 on
            # leaving the pre-fight menus. Skip replays starting mid-round.
            state_key = f'watch_{state:08x}'
            first = rows.index(active[0])
            start = next((i for i in range(first-1, -1, -1)
                          if int(rows[i][state_key]) == 0x0402 and
                          (i == 0 or int(rows[i-1][state_key]) != 0x0402)), None)
            if start is not None:
                def delta(i, j, key):
                    return int(rows[j][key]) - int(rows[i][key])
                def gap(i):
                    return delta(i, i+1, 'display_frame')
                page_key = f'watch_{pages:08x}'
                print(f"Round setup guest {rows[start]['counter']}–{rows[first]['counter']} "
                      f"took {delta(start, first, 'display_frame')} display frames, "
                      f"{delta(start, first, page_key)} ROM pages")
                for i in sorted(range(start, first), key=gap, reverse=True)[:3]:
                    audio = ''
                    if 'g_upload_bytes' in symbols:
                        key = 'watch_' + symbols['g_upload_bytes'][2:].lower()
                        audio = f", {delta(i, i+1, key)} audio upload bytes"
                    print(f"  Guest {rows[i]['counter']} waited {gap(i)} refreshes, "
                          f"{delta(i, i+1, page_key)} ROM pages{audio}")

            def change(address):
                key = f'watch_{address:08x}'
                return int(interval[-1][key]) - int(interval[0][key])
            def diff(name):
                return change(int(symbols[name], 16))
            total = diff('g_sdd1_transfers')
            ram = diff('g_sdd1_hits')
            poses = diff('g_pose_hits')
            disk = diff('g_pack_hits')
            decodes = total - ram - poses - disk
            print(f"Graphics in window {total}, RAM {ram}, poses {poses}, "
                  f"LZ10 {diff('g_pose_lz')}, disk {disk}, live decode {decodes}")
            print(f"Other paging in window {change(pages)} ROM pages, "
                  f"{diff('g_packed_ir_loads')} packed instruction loads")
            if args.check_resident and (poses <= 0 or decodes or disk):
                raise SystemExit('Fight window needed nonresident graphics')
        ticks = int(interval[-1]['display_frame']) - int(interval[0]['display_frame'])
        print(f"Guest {start_guest}–{end_guest} took {ticks} display frames ({1200 * 59.826 / ticks:.2f} fps)")
count = int(last['counter'])
transfers = watch('g_sdd1_transfers')
print(f'{count} completed guest frames, {transfers} S-DD1 transfers, screenshot in {out}')
print(f"Cache reused {watch('g_sdd1_hits')} transfers ({watch('g_sdd1_saved')} bytes)")
if all(name in symbols for name in pack_watch):
    print(f"Disk cache served {watch('g_pack_hits')} transfers ({watch('g_pack_bytes')} bytes), "
          f"{watch('g_pack_misses')} unknown keys, {watch('g_pack_errors')} read errors")
    if watch('g_pack_errors'):
        raise SystemExit("Asset cache validation failed")
if all(name in symbols for name in pose_watch):
    print(f"Pose pair {watch('g_pose_pair'):05x}, {watch('g_pose_bytes')} bytes, "
          f"{watch('g_pose_hits')} hits, {watch('g_pose_lz')} LZ10")
if (count < args.minimum or transfers < (100 if args.idle else 440) or watch('g_sfa2_nmis') < count-5
        or args.frames-int(last['display_frame']) > 30):
    raise SystemExit('Guest fell short of the smoke test or stopped progressing')

