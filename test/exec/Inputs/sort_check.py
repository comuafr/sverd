# The arrays of test/exec/sort-numpy.sverd, and what NumPy makes of them.
import sys
import numpy as np

names = ["i4", "u8", "i1", "f4", "f8", "random"]
if sys.argv[1] == "write":
    r = np.random.default_rng(1)
    special = [np.nan, np.inf, -np.inf, 0.0, -0.0]
    few = r.integers(-300, 300, 5000)
    floats = np.concatenate([few / 8, np.repeat(special, 20)])
    r.shuffle(floats)
    arrays = {
        "i4": few.astype("<i4"),
        "u8": r.integers(0, 2**64 - 1, 3000, dtype="u8", endpoint=True),
        "i1": r.integers(-128, 128, 2000).astype("i1"),
        "f4": floats.astype("<f4"),
        "f8": floats,
        "random": r.normal(size=30000),
    }
    for name, a in arrays.items():
        np.save(name + ".npy", a)
        np.save(name + "_v.npy", np.concatenate([r.choice(a, 200), a.min(keepdims=True), a.max(keepdims=True)]))
else:
    for name in names:
        a, v = np.load(name + ".npy"), np.load(name + "_v.npy")
        load = lambda what: np.load(f"{name}_{what}.npy")
        s = np.sort(a)
        assert np.array_equal(load("sorted"), s, equal_nan=s.dtype.kind == "f"), name
        assert np.array_equal(load("arg"), np.argsort(a, kind="stable")), name
        assert np.array_equal(load("left"), np.searchsorted(s, v)), name
        assert np.array_equal(load("right"), np.searchsorted(s, v, side="right")), name
