// ccedar -- C++ implementation of Character-wise, Efficiently-constructable Double ARray trie
//  $Id: ccedar_core.h 2216 2026-12-01 06:13:39Z ynaga$
// Copyright (c) 2022-present Naoki Yoshinaga <ynaga@iis.u-tokyo.ac.jp>
#pragma once
#include <stdint.h>
#include <vector>
#include <algorithm>

namespace ccedar {
  struct da_core { // double array trie with int value
    enum { VALUE_FLAG = 1U << 31, VALUE_MASK = ~VALUE_FLAG };
    struct node {
      union { uint64_t r; struct { int base, check; }; };
      node (int base_ = 0, int check_ = 0) : base (base_), check (check_) {}
    };
    da_core (void* p = NULL, size_t size_ = 0) : _array (static_cast <node*> (p)), _size (size_) {}
    node* array () const { return _array; }
    size_t size () const { return  _size; }
    node*  _array;
    size_t _size;
  };
  struct trie_node {
    int flag : 8, label : 24, parent;
    union { int child, id; };
    trie_node (int parent_ = 0, int label_ = 0) : flag (0), label (label_), parent (parent_), child (0) {}
  };
  template <int KEY_BITS>
  struct hash_trie : std::vector <trie_node> { // 12B/node hybrid trie (direct root table + inline first child + open-addressing hash)
    enum { PAT_BIT = 1, DICT_BIT = 2, ROOT_BITS = KEY_BITS < 16 ? KEY_BITS : 16 };
    hash_trie () : std::vector <trie_node> (1), _map (2, 0), _nentries (0), _root () {}
    int follow (int id, int label) {
      int c ((*this)[id].child), to (id || label >= (1 << ROOT_BITS) ? (c ? ((*this)[c].label == label ? c : _map[_probe (_map, id, label)]) : 0) : _root[label]);
      if (! to) {
        to = this->size ();
        this->push_back (trie_node (id, label));
        if (! id && label < (1 << ROOT_BITS)) _root[label] = to;
        else if (! c) (*this)[id].child = to;
        else _insert_map (id, label, to);
      }
      return to;
    }
    void clear_map () { std::vector <int> ().swap (_map); }
  protected:
    std::vector <int> _map;
    size_t _nentries;
    int    _root[1 << ROOT_BITS];
    size_t _probe (const std::vector <int>& m, int id, int label) const {
      const uint64_t k = (static_cast <uint64_t> (id) << KEY_BITS) | static_cast <uint32_t> (label);
      for (size_t h = ((k * 0x9e3779b97f4a7c15ull) >> 32) & (m.size () - 1);; h = (h + 1) & (m.size () - 1))
        if (! m[h] || ((*this)[m[h]].parent == id && (*this)[m[h]].label == label)) return h;
    }
    void _insert_map (int id, int label, int node_id) {
      if (++_nentries * 4 > _map.size () * 3) { // rehash at load factor 0.75
        std::vector <int> next (_map.size () * 2, 0);
        for (size_t i = 0; i < _map.size (); ++i)
          if (const int to = _map[i]) next[_probe (next, (*this)[to].parent, (*this)[to].label)] = to;
        _map.swap (next);
      }
      _map[_probe (_map, id, label)] = node_id;
    }
  };
  template <int KEY_BITS>
  struct da_builder : da_core, hash_trie <KEY_BITS> { // static double array builder with frequency-guided packing
    enum { MAX_KEY_CODE = 1 << KEY_BITS, WSHIFT = 8 };
    using da_core::size;
    da_builder () : _info (1, std::make_pair (0u, -1)), _skip () {}
    int& add (const int* key, int len, size_t weight = 0) {
      int id = 0;
      for (weight = (weight << WSHIFT) + 1; len--; ++key) {
        id = this->follow (id, *key);
        if (static_cast <size_t> (id) == _info.size ()) _info.push_back (std::make_pair (0u, -1));
        _info[id].first += weight;
      }
      return _info[id].second;
    }
    void build (const uint64_t* values, int ti_max) { // static build from hash-based trie
      this->clear_map ();
      const size_t n (hash_trie <KEY_BITS>::size ());
      std::vector <uint64_t> order (n);
      std::vector <int> next (n);
      for (size_t i = 0; i < n; ++i)
        order[i] = (static_cast <uint64_t> (_info[i].first) << 32) | ~static_cast <uint32_t> (i), (*this)[i].child = 0;
      for (size_t i = 1; i < n; ++i) {
        next[i] = (*this)[(*this)[i].parent].child;
        (*this)[(*this)[i].parent].child = i;
      }
      (*this)[0].parent = 0; // reuse parent as DA node position (from)
      std::sort (order.rbegin (), order.rend () - 1); // root is pinned at index 0
      _realloc_array (((n >> KEY_BITS) + 2) << KEY_BITS);
      int labels[MAX_KEY_CODE], start (0), max_base (0);
      for (size_t i = 0; i < n; ++i) {
        const int id (~static_cast <uint32_t> (order[i])), from ((*this)[id].parent), child ((*this)[id].child);
        const bool has_value (_info[id].second != -1);
        if (! has_value && ! child) continue;
        int target (0), nlabels (0);
        if (! has_value) // value node, or else the heaviest child, is chosen
          for (int fc (child), c (fc); c; c = next[c])
            if (_info[c].first >= _info[fc].first) target = (*this)[fc = c].label;
        for (int c = child; c; c = next[c])
          if ((*this)[c].label != target) labels[nlabels++] = (*this)[c].label;
        while (static_cast <size_t> (start) < _free.size () && ! _free[start]) ++start;
        const int base = _find_base (target, labels, nlabels, start, order[i] >> (32 + WSHIFT + 4));
        max_base = std::max (max_base, base);
        _array[from].base = base | (has_value && (! id || (*this)[id].label > ti_max) ? static_cast <int> (VALUE_FLAG) : 0);
        if (has_value) _array[_use (base)].r = values[_info[id].second] | static_cast <uint64_t> (VALUE_FLAG) << 32;
        for (int c = child; c; c = next[c])
          _array[_use ((*this)[c].parent = base ^ (*this)[c].label)].check = from;
      }
      _size = ((max_base >> KEY_BITS) + 1) << KEY_BITS;
    }
  private:
    std::vector <std::pair <uint32_t, int> > _info;
    std::vector <node>                       _buf;
    std::vector <uint64_t>                   _free;
    int _skip[64];
    int _use (int e) { _free[e >> 6] &= ~(1ull << (e & 63)); return e; }
    void _realloc_array (size_t size_n) {
      _buf.resize  (size_n, node (-1, -1));
      _free.resize (size_n >> 6, ~0ull);
      _array = &_buf[0];
      if (! _size) _array[0].base = 0, _free[0] = ~1ull;
      _size = size_n;
    }
    int _find_base (int target, const int* labels, int nlabels, int start, bool is_top) {
      int deltas[MAX_KEY_CODE], same_word (1), deg (nlabels < 32 ? nlabels : 58 - __builtin_clz (nlabels));
      for (int m = 0; m < nlabels; ++m)
        if ((deltas[m] = labels[m] ^ target) < 64)
          std::swap (deltas[m], deltas[same_word++ - 1]);
      for (int w = is_top ? start : std::max (start, _skip[deg]);; ++w) {
        if (static_cast <size_t> (w) >= _free.size ()) _realloc_array (_size + MAX_KEY_CODE);
        uint64_t vb = _free[w];
        if (__builtin_popcountll (vb) < same_word) continue;
        if (w == (target >> 6)) vb &= ~(1ull << (target & 63));
        for (int m = 0; m < nlabels && vb; ++m) {
          const int d = deltas[m];
          uint64_t x = _free[w ^ (d >> 6)];
          if (! x) { vb = 0; break; }
          if (~x && (d & 63))
            for (uint64_t s (32), mask (~0ull >> 32); s; s >>= 1, mask ^= mask << s)
              if (d & s) x = ((x & mask) << s) | ((x >> s) & mask);
          vb &= x;
        }
        if (vb) {
          if (! is_top) _skip[deg] = w;
          return ((w << 6) + __builtin_ctzll (vb)) ^ target;
        }
      }
    }
  };
}
