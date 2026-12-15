#!/usr/bin/env python3
"""Compare les résultats d'un exemple à ceux de ses références.

    compare.py [--rtol R] [--atol A] nom...

Pour chaque nom, lit `sverd_<nom>.npy` et `c_<nom>.npy`, `cpp_<nom>.npy`,
`f90_<nom>.npy` dans le répertoire courant. Les formes et les types doivent
être les mêmes. Des entiers sont comparés bit à bit ; des flottants par
`max|ref - sverd| <= rtol * max|sverd| + atol`. Le statut est 1 au premier
désaccord.
"""
import argparse
import sys

import numpy as np

REFERENCES = ("c", "cpp", "f90")


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--rtol", type=float, default=1e-12)
    parser.add_argument("--atol", type=float, default=0.0)
    parser.add_argument("names", nargs="+")
    args = parser.parse_args()
    ok = True
    for name in args.names:
        ours = np.load("sverd_%s.npy" % name)
        if np.issubdtype(ours.dtype, np.floating) and not np.all(np.isfinite(ours)):
            print("%s: sverd has values that are not finite" % name)
            ok = False
            continue
        worst = 0.0
        agree = True
        for ref in REFERENCES:
            theirs = np.load("%s_%s.npy" % (ref, name))
            if theirs.shape != ours.shape or theirs.dtype != ours.dtype:
                print("%s: %s is %s %s, sverd is %s %s"
                      % (name, ref, theirs.dtype, theirs.shape, ours.dtype, ours.shape))
                agree = False
                continue
            if np.issubdtype(ours.dtype, np.integer):
                if not np.array_equal(ours, theirs):
                    print("%s: %s differs from sverd in %d of %d integers"
                          % (name, ref, int(np.count_nonzero(ours != theirs)), ours.size))
                    agree = False
                continue
            scale = float(np.max(np.abs(ours))) if ours.size else 0.0
            diff = float(np.max(np.abs(theirs - ours))) if ours.size else 0.0
            worst = max(worst, diff / scale if scale else diff)
            if not diff <= args.rtol * scale + args.atol:
                print("%s: %s differs from sverd by %.3g (largest value %.3g, rtol %.3g)"
                      % (name, ref, diff, scale, args.rtol))
                agree = False
        if agree:
            print("%s: %s agree with sverd (largest relative difference %.2g)"
                  % (name, " ".join(REFERENCES), worst))
        ok = ok and agree
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
