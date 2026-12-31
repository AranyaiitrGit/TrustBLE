"""Record training data from the running board over SWD (CMSIS-DAP).

Switches the coin motor (P1_6) off and on and copies the firmware's sample window
from RAM. The DC motor must be running. Needs MSDK (MAXIM_PATH) and a built
firmware/build/max32655.elf that matches what is on the board.

    python3 record.py --out data/my_recording.npz
"""
import argparse, os, subprocess, tempfile, time
from pathlib import Path
import numpy as np

ap = argparse.ArgumentParser()
ap.add_argument('--out', required=True)
ap.add_argument('--rounds', type=int, default=5)
ap.add_argument('--windows', type=int, default=16)
args = ap.parse_args()

sdk = Path(os.environ['MAXIM_PATH'])
elf = Path(__file__).resolve().parent.parent / 'firmware' / 'build' / 'max32655.elf'
nm = sdk / 'Tools/GNUTools/10.3/bin/arm-none-eabi-nm'
symbols = subprocess.check_output([str(nm), str(elf)], text=True)
addr = next(l.split()[0] for l in symbols.splitlines() if l.split()[-1] == 'window_buf')
OCD = sdk / 'Tools/OpenOCD'

def ocd(command):
    subprocess.run([str(OCD / 'openocd'), '-s', str(OCD / 'scripts'),
                    '-f', 'interface/cmsis-dap.cfg', '-f', 'target/max32655.cfg',
                    '-c', 'init', '-c', command, '-c', 'shutdown'],
                   check=True, capture_output=True, timeout=60)

samples, rounds, coin = [], [], []
with tempfile.TemporaryDirectory() as tmp:
    dump = Path(tmp) / 'window.bin'
    try:
        for r in range(args.rounds):
            for on in (0, 1):
                ocd('mww %s 0x40' % ('0x4000901C' if on else '0x40009020'))
                time.sleep(3)
                for _ in range(args.windows):
                    ocd('dump_image {%s} 0x%s 3072' % (dump, addr))
                    samples.append(np.fromfile(dump, '<i4').reshape(256, 3))
                    rounds.append(r)
                    coin.append(on)
                    time.sleep(0.5)
                print('round', r + 1, 'on' if on else 'off', 'done')
    finally:
        ocd('mww 0x40009020 0x40')  # coin motor off

np.savez_compressed(args.out, samples=np.array(samples), round=np.array(rounds),
                    coin_on=np.array(coin))
print('saved', len(samples), 'windows to', args.out)
