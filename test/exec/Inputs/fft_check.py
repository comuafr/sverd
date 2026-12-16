# The signals of test/exec/fft-numpy.sverd, and what numpy.fft makes of them.
import sys
import numpy as np

large = [512, 1000, 1024, 1155, 2048, 2187, 3125, 4096, 4099, 31**2 * 4, 37 * 64, 53**2, 6000, 10007, 65536, 100003]
lengths = np.array(list(range(1, 301)) + large, dtype="i8")
shapes = [(1, 1), (8, 5), (37, 64), (1, 12), (30, 1)]
if sys.argv[1] == "write":
    r = np.random.default_rng(3)
    total = lengths.sum()
    x = r.normal(size=total) + 1j * r.normal(size=total)
    np.save("lengths.npy", lengths)
    np.save("x8.npy", x)
    np.save("x4.npy", x.astype("c8"))
    np.save("r8.npy", x.imag)
    np.save("r4.npy", x.imag.astype("f4"))
    for k, shape in enumerate(shapes):
        np.save(f"m{k}.npy", r.normal(size=shape) + 1j * r.normal(size=shape))
else:
    for size, eps in (("8", 2.2e-16), ("4", 1.2e-7)):
        x = np.load(f"x{size}.npy").astype("c16")
        r = np.load(f"r{size}.npy").astype("f8")
        got = {what: np.load(what + size + ".npy") for what in "fbhc"}
        assert got["f"].dtype == ("c16" if size == "8" else "c8"), got["f"].dtype
        at = 0
        for n in lengths:
            part = slice(at, at + n)
            some = slice(at, at + n // 2 + 1)
            for what, where, want in (
                ("f", part, np.fft.fft(x[part])),
                ("b", part, np.fft.ifft(x[part])),
                ("h", some, np.fft.rfft(r[part])),
                ("c", part, np.fft.irfft(x[some], n)),
            ):
                # The error of a good transform is a few units of the last
                # place of the norm, and grows as log n.
                far = np.linalg.norm(got[what][where] - want) / np.linalg.norm(want)
                assert far < 3 * eps * (1 + np.log2(n)), (what + size, n, far / eps)
            at += n
    for k in range(len(shapes)):
        m = np.load(f"m{k}.npy")
        assert np.allclose(np.load(f"m{k}_f.npy"), np.fft.fft2(m), rtol=0, atol=1e-11), k
        assert np.allclose(np.load(f"m{k}_b.npy"), np.fft.ifft2(m), rtol=0, atol=1e-13), k
