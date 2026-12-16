# The arrays of test/exec/stats-numpy.sverd, and what NumPy says of them.
import sys
import numpy as np

names = ["normal", "edges", "far", "two", "nan", "matrix", "cube", "single"]
r = np.random.default_rng(2)
if sys.argv[1] == "write":
    arrays = {
        "normal": r.normal(size=10001),
        # On the limits of the parts, and next to them.
        "edges": np.concatenate([f(np.concatenate([np.linspace(-2, 3, 11), np.linspace(-1, 0.1, 8)]))
                                 for f in (lambda x: x, lambda x: np.nextafter(x, 9), lambda x: np.nextafter(x, -9))]),
        # Large numbers that are near one another: a variance by the
        # difference of two sums would have no right digit.
        "far": 1e9 + r.normal(size=5000),
        "two": np.array([1.5, -0.5]),
        "nan": np.array([1.0, np.nan, 2.0, 0.25]),
        "matrix": r.normal(size=(31, 17)),
        "cube": r.normal(size=(7, 5, 6)),
        "single": r.integers(-64, 64, 4000).astype("<f4") / 32,
        "pairs": np.cumsum(r.normal(size=(40, 6)), axis=1),
    }
    for name, a in arrays.items():
        np.save(name + ".npy", a)
else:
    def near(got, want, tolerance, what):
        got, want = np.asarray(got), np.asarray(want)
        assert got.shape == want.shape, (what, got.shape, want.shape)
        assert np.allclose(got, want, rtol=tolerance, atol=tolerance * 1e-2, equal_nan=True), (what, got, want)

    for name in names:
        a = np.load(name + ".npy")
        d = a.astype("f8")
        # The variance of `far` has the digits that 1e9 leaves.
        tolerance = {"single": 1e-6, "far": 1e-8}.get(name, 1e-12)
        want = [d.mean(), d.var(ddof=1), d.std(ddof=1), np.median(d), *np.quantile(d, np.arange(11) / 10)]
        near(np.load(name + "_stats.npy"), want, tolerance, name)
        for bins, limits in ((10, (-2, 3)), (7, (-1, 0.1)), (1, (0, 0.5))):
            h = np.histogram(d, bins, limits)[0]
            assert np.array_equal(np.load(f"{name}_h{bins}.npy"), h), (name, bins, h)
    m = np.load("pairs.npy")
    near(np.load("cov.npy"), np.cov(m, rowvar=False), 1e-11, "cov")
    near(np.load("cor.npy"), np.corrcoef(m, rowvar=False), 1e-11, "cor")
    rows = np.stack([m.mean(1), m.var(1, ddof=1), np.median(m, axis=1), np.cov(m)[:, 0]], axis=1)
    near(np.load("rows.npy"), rows, 1e-11, "rows")
