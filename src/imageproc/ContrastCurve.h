// Copyright (C) 2026  ScanTailor Alternative contributors
// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

#ifndef SCANTAILOR_IMAGEPROC_CONTRASTCURVE_H_
#define SCANTAILOR_IMAGEPROC_CONTRASTCURVE_H_

namespace imageproc {

// A power function and an S-curve built on it, computed from float multiplies, adds and one division only
// (exp2(p * log2(x)) with polynomials). Every variant (plain C++, SSE2, NEON) performs the same operations in the
// same order, so all of them return the same bits on every CPU. The results differ slightly from std::pow:
// relative error below 1e-5 for 0 < x < 1 and 0 <= p <= 8 (below 3e-6 for 1 <= p <= 2 and results >= 1e-3,
// the range restoration uses), as long as the result is at least 2^-100; smaller
// results are clamped to about 2^-126 instead of reaching zero.

// out[i] = in[i]^power for 0 < in[i] <= 1. Values at or below the smallest normal float are treated as that value.
void powRow(const float* in, float* out, int count, float power);
void powRowPlain(const float* in, float* out, int count, float power);

// out[i] = x^p / max(x^p + (1-x)^p, 1e-8) with x = in[i] in [0, 1]; 0 and 1 map to themselves.
// This is the contrast curve of paper restoration.
void contrastCurveRow(const float* in, float* out, int count, float power);
void contrastCurveRowPlain(const float* in, float* out, int count, float power);

}  // namespace imageproc

#endif
