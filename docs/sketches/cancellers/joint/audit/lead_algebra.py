#!/usr/bin/env python3
# The audit's lead check of three claims of the design's algebra
# (docs/audits/2026-12-16-joint-update-design.md, findings 14 to 16), in numpy, in double, written
# from the design's equations and not from the sketch's code. Throwaway evidence: nothing in the
# library builds on it.
#
#   python3 docs/sketches/cancellers/joint/audit/lead_algebra.py
#
# discount: section 4's rules for the downdate's discount at two references, P - c x x^H / (2 D),
# x = P conj(U), D = U^T P conj(U) + floor. Over random positive definite P, spectra U, floors and
# discounts nu in (0, 1], how many results are not positive semidefinite under the least of the two
# discounts, under the larger, under each entry scaled by the square root of the two discounts'
# product, and under each variance its own discount with the covariance the least; and the sketch
# reviewer's example.
# uncorrelated: one bin, one partition, two references independent and white, the true filter a
# random walk of transition A, noise at 30 dB below the echo: the joint form and the diagonal form
# (each partition's covariance a diagonal) side by side, the pair's covariance after one update
# from a diagonal prior, the joint form's largest normalised covariance and both misalignments.
# weak: section 7.2's NLMS forms at rest, S = [[1, rho], [rho, 1]] in a bin, eps 1 % of its trace,
# the step along S's weaker eigenvector over the library's: instantaneous mu / (lambda_min + eps),
# smoothed (a third of the step over the smoothed S, at rest S), floored (3 S + S at the whole step),
# against the library's mu / (tr S + eps).
#
# Copyright 2026 Timothy Place
import numpy as np


def psd_min(m):
    return np.linalg.eigvalsh((m + m.conj().T) / 2).min()


def discount():
    rng = np.random.default_rng(7)
    draws = 200_000
    bad = {"least": 0, "larger": 0, "square root": 0, "own and least": 0}
    for _ in range(draws):
        a = rng.normal(size=(2, 2)) + 1j * rng.normal(size=(2, 2))
        p = a @ a.conj().T + 1e-9 * np.eye(2)
        u = rng.normal(size=2) + 1j * rng.normal(size=2)
        floor = rng.uniform(0.0, 1.0)
        nu = rng.uniform(0.0, 1.0, size=2)
        x = p @ u.conj()
        d = (u @ p @ u.conj()).real + floor
        full = np.outer(x, x.conj()) / d
        n = np.diag(np.sqrt(nu))
        own_least = full * min(nu)
        own_least[0, 0] = full[0, 0] * nu[0]
        own_least[1, 1] = full[1, 1] * nu[1]
        rules = {
            "least": min(nu) * full,
            "larger": max(nu) * full,
            "square root": n @ full @ n,
            "own and least": own_least,
        }
        for name, delta in rules.items():
            if psd_min(p - delta / 2) < -1e-12 * np.abs(p).max():
                bad[name] += 1
    for name, count in bad.items():
        print(f"[ lead ] discount {name:14s} not positive semidefinite in {count} of {draws} draws")
    p = np.array([[1.0, 0.99], [0.99, 1.0]])
    u = np.array([1.0, 0.0])
    x = p @ u
    d = u @ p @ u
    nu = np.array([1.0, 0.1])
    n = np.diag(np.sqrt(nu))
    for name, delta in (("least", min(nu) * np.outer(x, x) / d), ("square root", n @ np.outer(x, x) @ n / d)):
        ev = np.linalg.eigvalsh(p - delta / 2)
        print(f"[ lead ] discount P = [[1, .99], [.99, 1]], U = (1, 0), nu = (1, 0.1), {name}: "
              f"eigenvalues {ev[0]:.3f}, {ev[1]:.3f}")


def uncorrelated():
    rng = np.random.default_rng(11)
    a2 = 0.9998 ** 2
    q = 1.0 - a2
    hops = 20_000
    w_true = (rng.normal(size=2) + 1j * rng.normal(size=2)) / np.sqrt(2)
    w_j = np.zeros(2, complex)
    w_d = np.zeros(2, complex)
    p_j = np.eye(2, dtype=complex)
    p_d = np.ones(2)
    noise = 10 ** (-30 / 20)
    largest = 0.0
    first = None
    err_j = []
    err_d = []
    for k in range(hops):
        w_true = 0.9998 * w_true + np.sqrt(q) * (rng.normal(size=2) + 1j * rng.normal(size=2)) / np.sqrt(2)
        u = (rng.normal(size=2) + 1j * rng.normal(size=2)) / np.sqrt(2)
        y = u @ w_true + noise * (rng.normal() + 1j * rng.normal()) / np.sqrt(2)
        # joint
        p_j = a2 * p_j + q * np.diag(np.abs(w_j) ** 2)
        e = y - u @ w_j
        d = (u @ p_j @ u.conj()).real + noise ** 2
        x = p_j @ u.conj()
        w_j = w_j + x * e / d
        p_j = p_j - 0.5 * np.outer(x, x.conj()) / d
        if first is None:
            first = abs(p_j[0, 1]) / np.sqrt(p_j[0, 0].real * p_j[1, 1].real)
        largest = max(largest, abs(p_j[0, 1]) / np.sqrt(p_j[0, 0].real * p_j[1, 1].real))
        # diagonal
        p_d = a2 * p_d + q * np.abs(w_d) ** 2
        e = y - u @ w_d
        d = (np.abs(u) ** 2 @ p_d) + noise ** 2
        w_d = w_d + p_d * u.conj() * e / d
        p_d = p_d - 0.5 * p_d ** 2 * np.abs(u) ** 2 / d
        err_j.append(np.sum(np.abs(w_j - w_true) ** 2) / np.sum(np.abs(w_true) ** 2))
        err_d.append(np.sum(np.abs(w_d - w_true) ** 2) / np.sum(np.abs(w_true) ** 2))
    print(f"[ lead ] uncorrelated: after one update from a diagonal prior |rho| = {first:.4f}; "
          f"largest |rho| over {hops} hops {largest:.3f}")
    for lo, hi in ((0, 50), (50, 5000), (5000, 20000)):
        j = 10 * np.log10(np.mean(err_j[lo:hi]))
        dg = 10 * np.log10(np.mean(err_d[lo:hi]))
        print(f"[ lead ] uncorrelated: hops {lo} to {hi}, misalignment joint {j:.2f} dB, diagonal {dg:.2f} dB")


def weak():
    mu = 1.0
    for rho in (0.9, 0.99, 0.999, 1.0):
        s = np.array([[1.0, rho], [rho, 1.0]])
        eps = 0.01 * np.trace(s)
        lam = np.linalg.eigvalsh(s).min()
        library = mu / (np.trace(s) + eps)
        inst = mu / (lam + eps)
        smoothed = mu / 3 / (lam + eps)
        floored = mu / (4 * lam + eps)
        print(f"[ lead ] weak rho {rho}: over the library's, instantaneous {inst / library:.2f}, "
              f"smoothed {smoothed / library:.2f}, floored {floored / library:.2f}")


discount()
uncorrelated()
weak()
