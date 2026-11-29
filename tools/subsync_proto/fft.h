// A small complex FFT (iterative radix-2, in place), written for the subtitle sync prototype.
// Only what the alignment needs: sizes that are powers of two, float precision (the signals are
// +1/-1 sequences of at most a few hundred thousand values, so sums stay exact enough).
#pragma once
#include <cmath>
#include <complex>
#include <cstddef>
#include <vector>

namespace subsync {

using cfloat = std::complex<float>;

// One table of twiddles and bit reversals per size, built once and reused for every transform.
class Fft {
 public:
  explicit Fft(size_t n) : n_(n), rev_(n), tw_(n / 2) {
    int bits = 0;
    while ((size_t(1) << bits) < n) ++bits;
    for (size_t i = 0; i < n; ++i) {
      size_t r = 0;
      for (int b = 0; b < bits; ++b) if (i & (size_t(1) << b)) r |= size_t(1) << (bits - 1 - b);
      rev_[i] = (uint32_t)r;
    }
    for (size_t i = 0; i < n / 2; ++i) {
      const double a = -6.283185307179586 * (double)i / (double)n;
      tw_[i] = cfloat((float)std::cos(a), (float)std::sin(a));
    }
  }
  size_t size() const { return n_; }

  // forward (inverse = false) or inverse without the 1/n scale
  void run(std::vector<cfloat>& x, bool inverse) const {
    for (size_t i = 0; i < n_; ++i) if (i < rev_[i]) std::swap(x[i], x[rev_[i]]);
    for (size_t len = 2; len <= n_; len <<= 1) {
      const size_t half = len / 2, step = n_ / len;
      for (size_t i = 0; i < n_; i += len) {
        for (size_t j = 0; j < half; ++j) {
          cfloat w = tw_[j * step];
          if (inverse) w = std::conj(w);
          const cfloat u = x[i + j], v = x[i + j + half] * w;
          x[i + j] = u + v;
          x[i + j + half] = u - v;
        }
      }
    }
  }

 private:
  size_t n_;
  std::vector<uint32_t> rev_;
  std::vector<cfloat> tw_;
};

inline size_t next_pow2(size_t n) { size_t p = 1; while (p < n) p <<= 1; return p; }

}  // namespace subsync
