"""Convert a serial capture from the capture firmware into a CSV file.

The capture firmware prints, for each window:

    # window N
    N,0,ax,ay,az
    ...
    N,199,ax,ay,az
    # end of window N

Some serial terminals drop the line breaks when saving to a file, so the
parser removes them and then reads the text strictly, sample by sample.

Usage: python parse_capture.py capture.txt ../data/circle.csv
"""
import re
import sys

SAMPLES = 200
VALUE = r'(-?\d+\.\d{2})'
TRIPLE = re.compile(VALUE + ',' + VALUE + ',' + VALUE)


def parse(text):
    text = text.replace('\r', '').replace('\n', '')
    windows = {}
    for match in re.finditer(r'# window (\d+?)\1,0,', text):
        n = int(match.group(1))
        pos = match.start() + len(f'# window {n}')
        samples = []
        for i in range(SAMPLES):
            prefix = f'{n},{i},'
            if not text.startswith(prefix, pos):
                raise ValueError(f'window {n}: sample {i} not found: {text[pos:pos + 30]!r}')
            pos += len(prefix)
            values = TRIPLE.match(text, pos)
            if values is None:
                raise ValueError(f'window {n}: bad values in sample {i}')
            samples.append(values.groups())
            pos = values.end()
        if not text.startswith(f'# end of window {n}', pos):
            raise ValueError(f'window {n}: end marker missing')
        windows[n] = samples
    return windows


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    windows = parse(open(sys.argv[1], encoding='utf-8', errors='replace').read())
    with open(sys.argv[2], 'w') as out:
        out.write('window,sample,ax,ay,az\n')
        for n, samples in sorted(windows.items()):
            for i, (ax, ay, az) in enumerate(samples):
                out.write(f'{n},{i},{ax},{ay},{az}\n')
    print(f'{sys.argv[2]}: windows {sorted(windows)}')


if __name__ == '__main__':
    main()
