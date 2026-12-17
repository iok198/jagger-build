// Jagger -- C++ implementation of Pattern-based Japanese Morphological Analyzer
//  $Id: jagger.h 2217 2026-12-03 13:00:32Z ynaga $
// Copyright (c) 2022-present Naoki Yoshinaga <ynaga@iis.u-tokyo.ac.jp>
#pragma once
#include <sys/mman.h>
#include <unistd.h>
#include <fcntl.h>
#include <err.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cerrno>
#include <vector>
#include <string>
#include <algorithm>
#include <ccedar_core.h>

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#define ERR_IF(condition, format, ...) \
  if (condition) ::errx (1, __FILE__ " [%d]: " format, __LINE__, __VA_ARGS__)

#define UNK_LEMMA ",*,*,*\n"

static inline int8_t u8_len (uint8_t c) // find UTF8 length
{ int8_t n = __builtin_clz (~static_cast <uint32_t> (c) << 24); return n + ! n; }

static inline int byte2cp (const char** p) { // decode UTF-8
  const uint8_t* const q = reinterpret_cast <const uint8_t*> (*p);
#define B(n,i) ((q[i] & 0x3f) << (6 * (n - i))) // fetch values in trailing bytes
  return // increment *p by the length in bytes
    (*q & 0xf0) == 0xe0 ? (*p += 3, (*q & 0xf) << 12 | B(2,1) | B(2,2)) :
    (*q & 0x80) == 0    ? (*p += 1,  *q) :
    (*q & 0xe0) == 0xc0 ? (*p += 2, (*q & 0x1f) << 6 | B(1,1)) :
                          (*p += 4, (*q & 0x7) << 18 | B(3,1) | B(3,2) | B(3,3));
#undef B
}

static inline int cp2byte (int cp, char* p) { // encode UTF-8
  int b ((cp > 0xffff) + (cp > 0x7ff) + (cp > 0x7f)), b_ (b + 1);
  for (p[0] = "\0\xc0\xe0\xf0"[b] | (cp >> (6 * b)); b; cp >>= 6) p[b--] = 0x80 | (cp & 0x3f);
  return b_;
}

namespace jagger {
  enum { BUF_SIZE = 1 << 18, CP_MAX = 0x10ffff };
  enum { KEY_BITS  = 14, PAT_BITS  = 7, FEAT_BITS = 9 }; // bits for key, pattern and features
  enum { NUM = 1 << 0, ALPHA = 1 << 1, KANA = 1 << 2, OTHER = 0, ANY = 7 };
  struct pattern_value_t { // packed representation for pattern value
    union { uint64_t r; struct { uint32_t r0, r1; }; };
#define _(r,f,s,m) int f () const { return (r >> s) & ((1u << m) - 1); } \
                   void f (uint32_t v) { r &= ~(((1u << m) - 1) << s); r |= v << s; }
    _(r0,shift,25,7)  _(r0,ti,16,9)    _(r0,core_fs_len,9,7) _(r0,fs_len,0,9)
    _(r1,concat,31,1) _(r1,ct,27,4) _(r1,fs_offset,0,27)
#undef _
    pattern_value_t (uint32_t shift_ = 0, uint32_t ti_ = 0, uint32_t core_fs_len_ = 0, uint32_t fs_len_ = 0, uint32_t ct_ = 0, uint32_t fs_offset_ = 0) : r0 ((shift_ << 25) | (ti_ << 16) | (core_fs_len_ << 9) | fs_len_), r1 ((ct_ << 27) | fs_offset_) {}
  };
  struct pattern_info_t {
    int cnt, c, ti_prev;
    uint32_t shift : 7, ct : 4, fi : 21;
    pattern_info_t (int cnt_, int c_, int ti_prev_, int shift_, int ct_, int fi_) : cnt (cnt_), c (c_), ti_prev (ti_prev_), shift (shift_), ct (ct_), fi (fi_) {}
    bool operator< (const pattern_info_t& a) const
    { return cnt != a.cnt ? cnt < a.cnt : c != a.c ? c > a.c : ti_prev > a.ti_prev; }
  };
  struct sample_t {
    union { uint64_t r; struct { uint64_t fi : 21, shift : 7, ti_prev : 11, u : 25; }; };
    sample_t (uint64_t u_ = 0, uint64_t ti_prev_ = 0, uint32_t shift_ = 0, uint32_t fi_ = 0)
      : r ((u_ << 39) | (ti_prev_ << 28) | (shift_ << 21) | fi_) {}
    operator int () const { return r & ((1u << 28) - 1); } // packed (shift, fi)
  };
  struct feat_entry_t { int off, len, val; };
  struct feat_map_t : std::vector <feat_entry_t> { // open addressing
    int to_i (const char* k, int len, int val = -1) {
      size_t n (_slots.size ()), h (0);
      if (size () * 2 >= n) {
        _slots.assign (n = n ? n * 2 : 1, -1);
        for (size_t i = 0; i < size (); _slots[h] = i++)  // rehash
          for (h = _hash (&_s[(*this)[i].off], (*this)[i].len) & (n - 1); _slots[h] != -1; h = (h + 1) & (n - 1)) ; // linear probe
      }
      for (h = _hash (k, len) & (n - 1); _slots[h] != -1; h = (h + 1) & (n - 1))
        if ((*this)[_slots[h]].len == len && std::memcmp (&_s[(*this)[_slots[h]].off], k, len) == 0) return _slots[h];
      feat_entry_t e = { static_cast <int> (_s.size ()), len, val };
      push_back (e);
      _s.insert (_s.end (), k, k + len);
      return _slots[h] = size () - 1;
    }
    const char* key (size_t id) const { return &_s[(*this)[id].off]; }
    int  len (size_t id) const { return (*this)[id].len; }
    int& val (size_t id)       { return (*this)[id].val; }
  private:
    std::vector <int>  _slots;
    std::vector <char> _s;
    uint64_t _hash (const char* k, int len, uint64_t h = 0, uint64_t v = 0) const { // FxHash
      for (std::memcpy (&v, k + (len & ~7), len & 7), len &= ~7;; std::memcpy (&v, k + (len -= 8), 8))
        if (h = ((h << 5) | (h >> 59)) ^ v * 0x517cc1b727220a95ull, ! len) return h;
    }
  };
  struct simple_reader {
    simple_reader () : _buf (static_cast <char*> (std::malloc (BUF_SIZE))), _end (_buf + BUF_SIZE - 1), _p (_buf), _q (_p) { read (::isatty (0) ? 1 : 1 << PAT_BITS); } // 1 byte for sentinel
    ~simple_reader () { std::free (_buf); }
    void read (ssize_t need) {
      if (_p > _q) _p = _q; // a truncated UTF-8 char at EOF may move _p past _q
      std::memmove (_buf, _p, _q - _p);
      _q -= _p - _buf;
      _p = _buf;
      for (ssize_t n = 0; _q - _p < need && (n = ::read (0, _q, _end - _q)) > 0;) _q += n;
      *_q = '\0'; // read and set sentinel
    }
    const char* ptr () const { return _p; }
    void advance (size_t shift) { _p += shift; }
    bool readable (size_t min) const { return _p + min <= _q; }
  private:
    char * const _buf, * const _end, *_p, *_q;
  };
  struct simple_writer {
    simple_writer () : _buf (static_cast <char*> (std::malloc (BUF_SIZE))), _end (_buf + BUF_SIZE), _p (_buf) {}
    ~simple_writer () { flush (); std::free (_buf); }
    void flush () {
      for (const char* p = _buf; p < _p;) {
        const ssize_t w = ::write (1, p, _p - p);
        if (w > 0) p += w; else if (errno != EINTR) break;
      }
      _p = _buf;
    }
    template <int L> // fixed width memcpy by a factor of 2
    void write (const char* s)
    { std::memcpy (_p, s, L<2?1 : L<3?2 : L<5?4 : L<9?8 : 16); _p += L; }
    void write (const char* s, size_t len) {
      len <=  64 ? std::memcpy (_p, s,  64) :
      len <= 128 ? std::memcpy (_p, s, 128) : std::memcpy (_p, s, len);
      _p += len;
    }
    bool writable (size_t min) const { return _p + min <= _end; }
  private:
    char * const _buf, * const _end, *_p;
  };
}

namespace ccedar {
  struct char_da : ccedar::da_core {
    char_da (void* p = NULL, size_t size_ = 0) : da_core (p, size_) {}
    uint64_t longest_pattern_match (const char* p, int ti_prev, const uint16_t* const cp2i, int from = 0) const { // longest surface matching -> POS search
      const node* __restrict const array = _array; // localize
      for (int to (0); const int i = cp2i[byte2cp (&p)]; from = to)
        if (array[to = (array[from].base & VALUE_MASK) ^ i].check != from) break;
      for (const node* n = &array[from];; n = &array[from = n->check]) {
        const int b (n->base), base (b & VALUE_MASK), base_ (base ^ ti_prev);
        if (__builtin_expect (ti_prev, 1) && array[base_].check == from)
          return array[array[base_].base ^ 0].r; // POS node must have a value
        if (__builtin_expect (b & VALUE_FLAG, 1)) return array[base ^ 0].r;
      }
    }
  };
}
