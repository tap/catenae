"""The audit's lead check of the loop's -6.00 cells (docs/audits/2026-12-16-joint-update-design.md).

Pairs each seed set's stable gain with its sum misalignment over the loop driver's outputs (what
run.sh prints for the loop, one file or several) and prints how many sets read -6.00, the lowest
gain probed, how many of those had a filter not a number when the probe began, and which rows
whose mix change "howled in 5 of 5 sets" had every set at -6.00. Throwaway evidence.

    python3 docs/sketches/cancellers/joint/audit/lead_diverged.py loop*.txt

Copyright 2026 Timothy Place
"""
import re
import sys


def main(paths):
    pairs = lowest = lowest_nan = nan_elsewhere = 0
    every_set_lowest = set()
    mix = {}
    for path in paths:
        asg, sums = {}, {}
        with open(path, encoding="utf-8") as f:
            for line in f:
                m = re.match(r"\[ joint \] (.*), ASG: (.*); median", line)
                if m:
                    asg[m.group(1)] = m.group(2).split()
                    continue
                m = re.match(r"\[ joint \] (.*), sum: (.*); median", line)
                if m:
                    sums[m.group(1)] = m.group(2).split()
                    continue
                m = re.match(r"\[ joint \] (.*): a mix change howled in (\d) of 5 sets", line)
                if m:
                    mix[m.group(1)] = int(m.group(2))
        for row, gains in asg.items():
            for gain, misalignment in zip(gains, sums.get(row, [])):
                pairs += 1
                if gain == "-6.00":
                    lowest += 1
                    lowest_nan += "nan" in misalignment
                elif "nan" in misalignment:
                    nan_elsewhere += 1
            if all(g == "-6.00" for g in gains):
                every_set_lowest.add(row)
    print(f"[ lead ] {pairs} sets; {lowest} at -6.00, {lowest_nan} of them with a filter not a number; "
          f"{nan_elsewhere} not a number at another gain")
    for row, count in sorted(mix.items()):
        if count == 5:
            print(f"[ lead ] a mix change howled in 5 of 5 sets: {row}; every set at -6.00: "
                  f"{'yes' if row in every_set_lowest else 'no'}")


if __name__ == "__main__":
    main(sys.argv[1:])
