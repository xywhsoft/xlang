"""Compare color/test/oracle.c against exact HSV/HSL channels on a dyadic grid."""

import argparse
import json
import subprocess


def reference(mode, hue, saturation, value):
    # Hue in half-degrees, all other inputs in quarters. Evaluate each
    # channel by its periodic triangular wave, without a sector switch.
    def channel(offset):
        k = (hue + offset) % 720
        if mode == "v":
            wave = max(0, min(k, 480 - k, 120))
            numerator = value * (480 - saturation * wave)
            denominator = 1920
        else:
            wave = max(-60, min(k - 180, 540 - k, 60))
            numerator = 240 * value - min(value, 4 - value) * saturation * wave
            denominator = 960
        return (255 * numerator + denominator // 2) // denominator

    offsets = (600, 360, 120) if mode == "v" else (0, 480, 240)
    return "#" + "".join(f"{channel(offset):02X}" for offset in offsets)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("oracle", help="compiled color/test/oracle.c driver")
    args = parser.parse_args()
    rows = [(mode, h, s, v) for mode in "vl" for h in range(-720, 721)
            for s in range(5) for v in range(5)]
    commands = [f"{m} {h / 2} {s / 4} {v / 4}" for m, h, s, v in rows]
    result = subprocess.run([args.oracle], input="\n".join(commands) + "\n",
                            text=True, stdout=subprocess.PIPE, check=True, timeout=120)
    output = result.stdout.splitlines()
    if len(output) != len(rows):
        raise SystemExit(f"expected {len(rows)} lines, got {len(output)}")
    errors = {"v": 0, "l": 0}
    examples = {}
    for row, command, actual in zip(rows, commands, output):
        expected = reference(*row)
        if expected != actual:
            mode = row[0]
            errors[mode] += 1
            examples.setdefault(mode, [command, expected, actual])
    print(json.dumps(dict(cases=len(rows), mismatches=errors, examples=examples)))
    return int(any(errors.values()))


if __name__ == "__main__":
    raise SystemExit(main())
