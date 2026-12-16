"""Features of a window of acceleration samples.

Every signal (x, y, z and the magnitude m) gives five values: mean, standard
deviation, minimum, maximum and mean absolute change between consecutive
samples. The model uses only the seven in SELECTED, which do not depend on
how the board is oriented.
"""
import csv
from collections import defaultdict
from pathlib import Path

import numpy as np

CLASSES = ['still', 'shake', 'circle', 'up_down']
G = 9.80665
DATA = Path(__file__).resolve().parent.parent / 'data'

NAMES = [f'{f}_{s}' for f in ['mean', 'std', 'min', 'max', 'change'] for s in 'xyzm']
SELECTED = ['std_x', 'std_y', 'std_z', 'std_m', 'min_m', 'max_m', 'change_m']
SELECTED_INDEX = [NAMES.index(n) for n in SELECTED]


def all_features(a):
    """a: samples x 3 in m/s². Returns the 20 features, in g."""
    a = np.asarray(a, dtype=np.float64) / G
    m = np.linalg.norm(a, axis=1, keepdims=True)
    s = np.hstack([a, m])
    change = np.abs(np.diff(s, axis=0)).mean(axis=0)
    return np.concatenate([s.mean(0), s.std(0), s.min(0), s.max(0), change])


def features(a):
    """The seven features used by the model, in the order of SELECTED."""
    return all_features(a)[SELECTED_INDEX]


def load(data=DATA):
    """Returns the windows (200 x 3 arrays), their labels and their numbers."""
    windows, labels, numbers = [], [], []
    for label, name in enumerate(CLASSES):
        rows = defaultdict(list)
        with open(Path(data) / f'{name}.csv', newline='') as f:
            for r in csv.DictReader(f):
                rows[int(r['window'])].append([float(r['ax']), float(r['ay']), float(r['az'])])
        for n in sorted(rows):
            windows.append(np.asarray(rows[n]))
            labels.append(label)
            numbers.append(n)
    return windows, np.array(labels), np.array(numbers)
