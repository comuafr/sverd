# Reads what test/exec/io-npy.sverd wrote, and writes arrays for it to read.
import sys
import numpy as np

m = np.load("m.npy")
v = np.load("v.npy")
c = np.load("c.npy")
e = np.load("e.npy")
assert m.dtype == np.float64 and m.shape == (2, 3), (m.dtype, m.shape)
assert m.tolist() == [[0.5, 1.5, 2.5], [10.5, 11.5, 12.5]], m.tolist()
assert v.dtype == np.int32 and v.tolist() == [-3, -2, 1, 6], v
assert c.dtype == np.float32 and c.shape == (2, 2, 2), (c.dtype, c.shape)
assert c[1, 0, 1] == 101.0 and c[0, 1, 0] == 10.0, c
assert e.dtype == np.uint8 and e.shape == (0,), (e.dtype, e.shape)

a = np.arange(12, dtype=np.float64).reshape(3, 4) / 4
np.save("c_order.npy", a)
np.save("f_order.npy", np.asfortranarray(a))
np.save("ints.npy", np.array([7, -8, 9], dtype=np.int64))
np.save("cube.npy", np.arange(24, dtype=np.float32).reshape(2, 3, 4))
np.save("big_endian.npy", np.array([1.0, 2.0], dtype=">f8"))
np.save("flags.npy", np.array([True, False]))
print("numpy read them")
