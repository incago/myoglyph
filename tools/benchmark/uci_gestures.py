"""Offline UCI 481 gesture replay. No model export, device or HID access."""
import argparse
from collections import Counter
from hashlib import sha256
from pathlib import Path
import re
from zipfile import ZipFile

import numpy as np

DIGEST = "e82247b6478e5a1c5ad621c1f2cc1bb878547c51f01f4e6226abb2a4819ce4ee"
FILE = re.compile(r"EMG_data_for_gestures-master/(\d\d)/([12])_raw_data_.+\.txt")


def read_archive(path):
    if sha256(path.read_bytes()).hexdigest() != DIGEST:
        raise ValueError("expected the original UCI 481 ZIP, see research/uci-gestures.md")
    sessions = {}
    with ZipFile(path) as archive:
        for name in archive.namelist():
            match = FILE.fullmatch(name)
            if not match:
                continue
            key = tuple(map(int, match.groups()))
            if key in sessions:
                raise ValueError("duplicate session")
            lines = archive.read(name).splitlines()
            # The final sample of recording 34/1 has nine fields, no class.
            if key == (34, 1):
                if len(lines[-1].split()) != 9:
                    raise ValueError("unexpected recording tail")
                lines.pop()
            data = np.loadtxt(lines, skiprows=1)
            if (data.shape[1] != 10 or not np.isfinite(data).all()
                    or (np.diff(data[:, 0]) <= 0).any()
                    or not np.isin(data[:, -1], np.arange(8)).all()):
                raise ValueError("invalid time series")
            sessions[key] = data
    if set(sessions) != {(u, s) for u in range(1, 37) for s in (1, 2)}:
        raise ValueError("incomplete recording pairs")
    return sessions


def windows(data, ms):
    # Use elapsed time, never treat repeated rows as independent examples.
    out = []
    cuts = np.flatnonzero(np.diff(data[:, -1])) + 1
    for run in np.split(data, cuts):
        label = int(run[0, -1])
        if not 1 <= label <= 6:
            continue
        t = run[:, 0]
        for start in range(int(t[0]) + 250, int(t[-1]) - 250 - ms + 1, ms):
            lo, hi = np.searchsorted(t, [start, start + ms])
            if np.diff(np.r_[start, t[lo:hi], start + ms]).max() > 50:
                continue
            x = run[lo:hi, 1:9] * 1e6
            features = np.log1p(x.std(axis=0))
            out.append((label, features))
    return np.array([y for y, _ in out]), np.array([x for _, x in out])


def predict(x, centers, labels, margin, radii=None):
    dist = np.abs(x[:, None, :] - centers).sum(axis=2)
    first, second = np.sort(dist, axis=1)[:, :2].T
    confident = (second - first) > margin * second
    best = dist.argmin(axis=1)
    if radii is not None:
        confident &= first <= radii[best]
    return np.where(confident, labels[best], 0)


def evaluate(records, pooled, margin, holdout, radius=False):
    if pooled and radius:
        raise ValueError("radii require personal training data")
    # One template per user/class from recording 1. Recording 2 is test only.
    ids = sorted(u for u, s in records if s == 1)
    classes = np.arange(1, 7)
    centers = []
    for u in ids:
        y, x = records[u, 1]
        if not np.array_equal(np.unique(y), classes):
            raise ValueError("missing train class")
        centers.append([np.median(x[y == k], axis=0) for k in classes])
    centers = np.array(centers)
    totals = Counter()
    user_scores = []
    for i, u in enumerate(ids):
        bank = np.median(np.delete(centers, i, axis=0), axis=0) if pooled else centers[i]
        y, x = records[u, 2]
        if not np.array_equal(np.unique(y), classes):
            raise ValueError("missing test class")
        correct = active = 0
        for hidden in (range(2, 7) if holdout else [None]):
            keep = classes != hidden if hidden is not None else np.ones(6, bool)
            radii = None
            if radius:
                train_y, train_x = records[u, 1]
                radii = np.array([
                    1.5 * np.quantile(np.abs(train_x[train_y == k] - center).sum(axis=1), 0.9)
                    for k, center in zip(classes[keep], bank[keep], strict=True)
                ])
            pred = predict(x, bank[keep], classes[keep], margin, radii)
            known = (y > 1) & (y != hidden)
            unknown = y == hidden
            active += int(known.sum())
            correct += int(((pred == y) & known).sum())
            totals.update(dict(
                wrong=int((known & (pred > 1) & (pred != y)).sum()),
                silent=int((known & (pred <= 1)).sum()),
                rest=int((y == 1).sum()), rest_fired=int(((y == 1) & (pred > 1)).sum()),
                unseen=int(unknown.sum()), unseen_fired=int((unknown & (pred > 1)).sum())))
        totals.update(active=active, correct=correct)
        user_scores.append(correct / active)
    return dict(totals), np.array(user_scores)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archive", type=Path)
    sessions = read_archive(parser.parse_args().archive)
    print("files", len(sessions), "rows", sum(map(len, sessions.values())))
    for ms in (250, 500):
        records = {key: windows(data, ms) for key, data in sessions.items()}
        scores = []
        for pooled in (True, False):
            result, score = evaluate(records, pooled, 0, False)
            print(ms, "others" if pooled else "personal", result,
                  "user mean", round(score.mean(), 4), "median", round(np.median(score), 4))
            scores.append(score)
        print("personal wins/ties", (scores[1] > scores[0]).sum(), (scores[1] == scores[0]).sum())
        for margin in (0, 0.15, 0.30):
            for radius in (False, True):
                print(ms, "holdout", margin, "radius", radius,
                      evaluate(records, False, margin, True, radius)[0])


if __name__ == "__main__":
    main()
