// Jagger -- C++ implementation of Pattern-based Japanese Morphological Analyzer
//  $Id: train_jagger.cc 2216 2026-12-01 06:13:39Z ynaga$
// Copyright (c) 2022-present Naoki Yoshinaga <ynaga@iis.u-tokyo.ac.jp>
#include <jagger.h>

namespace jagger {
  struct pattern_builder { // build patterns from training data and dictionary
    typedef ccedar::hash_trie <21> trie_t;
    void extract_patterns (const std::string& train, const std::vector <std::string>& dict) {
      static const char* const chars_[] = {"0123456789０１２３４５６７８９〇一二三四五六七八九十百千万億兆数・", "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZａｂｃｄｅｆｇｈｉｊｋｌｍｎｏｐｑｒｓｔｕｖｗｘｙｚＡＢＣＤＥＦＧＨＩＪＫＬＭＮＯＰＱＲＳＴＵＶＷＸＹＺ", "ァアィイゥウェエォオカガキギクグケゲコゴサザシジスズセゼソゾタダチヂッツヅテデトドナニヌネノハバパヒビピフブプヘベペホボポマミムメモャヤュユョヨラリルレロヮワヰヱヲンヴヵヶヷヸヹヺーヽヾヿ", 0};
      static const int UC_SYM_BLOCK[][2] = { {0x0021, 0x002F}, {0x003A, 0x0040}, {0x005B, 0x0060}, {0x007B, 0x007E}, {0x00A1, 0x00BF}, {0x00D7, 0x00D7}, {0x00F7, 0x00F7}, {0x2000, 0x206F}, {0x20A0, 0x214F}, {0x2190, 0x2BFF}, {0x3000, 0x3004}, {0x3008, 0x303F}, {0x3200, 0x33FF}, {0xFE30, 0xFE4F}, {0xFE50, 0xFE6B}, {0xFF01, 0xFF0F}, {0xFF1A, 0xFF20}, {0xFF3B, 0xFF40}, {0xFF5B, 0xFF65}, {0xFFE0, 0xFFEF}, {0x10190, 0x1019C}, {0x1F000, 0x1FBFF}, {} };
      _tbag.to_i ("\tBOS", sizeof ("\tBOS") - 1);
      const int num_fi (_register_fs ("\t名詞,数詞,*,*" UNK_LEMMA)), sym_fi (_register_fs ("\t特殊,記号,*,*" UNK_LEMMA)), unk_fi (_register_fs ("\t名詞,普通名詞,*,*" UNK_LEMMA));
      trie_t trie;
      std::vector <char> cp2t (CP_MAX + 1, 0); // char type of cp
      std::vector <sample_t> samples;
      { // 1. register dictionary and character-type seed patterns
        std::fprintf (stderr, "reading seed patterns from dictionary...");
        std::vector <int> ti2c (1 << 11, 0); // POS count to find default pos for unseen words
        std::vector <std::pair <int, int> > seeds; // seed pattern (dict, char)
        for (std::vector <std::string>::const_iterator it = dict.begin (); it != dict.end (); ++it) {
          FILE* fp = std::fopen (it->c_str (), "r");
          ERR_IF (! fp, "cannot read from %s\n", it->c_str ());
          for (char line[BUF_SIZE]; std::fgets (line, BUF_SIZE, fp);) {
            const bool q = line[0] == '"';
            const char *c (line + q), *p (std::strchr (c, q ? '"' : ',')), *fs (_strchr_n (p + 1 + q, ',', 3));
            ERR_IF ((p - c) >> PAT_BITS, "increase PAT_BITS to add %s", c);
            *const_cast <char*> (fs) = '\t';
            int u = 0;
            while (c < p) u = trie.follow (u, byte2cp (&c));
            _add_seed (trie, seeds, u, _register_fs (fs), trie_t::DICT_BIT | trie_t::PAT_BIT);
          }
          std::fclose (fp);
        }
        std::fprintf (stderr, "done; %ld entries\n", seeds.size ());
        for (int i = 0; chars_[i]; ++i)
          for (const char* p = chars_[i]; const int cp = byte2cp (&p); cp2t[cp] = 1 << i)
            _add_seed (trie, seeds, trie.follow (0, cp), i ? unk_fi : num_fi, trie_t::PAT_BIT);
        for (int i = 0; UC_SYM_BLOCK[i][0]; ++i)
          for (int j = UC_SYM_BLOCK[i][0]; j <= UC_SYM_BLOCK[i][1]; ++j)
            _add_seed (trie, seeds, trie.follow (0, j), sym_fi, trie_t::PAT_BIT);
        const int seed_u_max = trie.size ();
        ERR_IF (seed_u_max >= (1 << 25), "too many trie nodes (%d)\n", seed_u_max);
        // 2. mine feature-sequence patterns from training corpus
        std::fprintf (stderr, "mining patterns from training data...");
        std::vector <int> cpos (1, 0), mpos (1, 0), fpos (1, 0), cps; // char/morpheme/fs offsets and cp sequence
        std::string fss; // concatenated feature strings in a sentence
        FILE* fp = std::fopen (train.c_str (), "r");
        ERR_IF (! fp, "cannot read from %s\n", train.c_str ());
        for (char line[BUF_SIZE]; std::fgets (line, BUF_SIZE, fp);)
          if (const char* f = std::strchr (line, '\t')) {
            ERR_IF ((f - line) >> PAT_BITS, "increase PAT_BITS for %.*s", static_cast <int> (f - line), line);
            for (const char *p = line, *q = p; p < f; q = p)
              cps.push_back (byte2cp (&p)), cpos.push_back (cpos.back () + static_cast <int> (p - q));
            fss.append (f);
            mpos.push_back (cps.size ()), fpos.push_back (fss.size ());
          } else {
            for (int j (0), ti_prev (0), num_m (mpos.size () - 1), ck_max (cps.size ()); j < num_m; ++j) {
              char* fs = &fss[fpos[j]];
              const int ci (mpos[j]), ci_end (mpos[j + 1]), shift (cpos[ci_end] - cpos[ci]), fs_len (fpos[j + 1] - fpos[j]), fi (_register_fs (fs, fs_len)), ti (_fbag.val (fi)), ts_len (_tbag.len (ti));
              ERR_IF (fs_len + 1u < ts_len + sizeof (UNK_LEMMA), "invalid lemma: %.*s", fs_len - ts_len, fs + ts_len);
              for (int m (ci_end), u (0), p (ci); m <= ck_max && cpos[m] - cpos[ci] < (1 << PAT_BITS); ++m) {
                while (p < m) u = trie.follow (u, cps[p++]);
                ERR_IF (u >= (1 << 25), "too many trie nodes (%d)\n", u);
                samples.push_back (sample_t (u, ti_prev, shift, fi));
                if (m == ci_end && ! (trie[u].flag & trie_t::DICT_BIT)) { // unseen word fallback
                  int ct (ANY);
                  for (int c = ci; ct && c < ci_end; ++c) ct &= cp2t[cps[c]];
                  if (ct != NUM) {
                    std::memcpy (fs + ts_len, UNK_LEMMA, sizeof (UNK_LEMMA) - 1);
                    ++ti2c[ti];
                    samples.push_back (sample_t (0, ti_prev, 0, _register_fs (fs, ts_len + sizeof (UNK_LEMMA) - 1, ti)));
                  }
                }
                if (! (trie[u].flag & trie_t::PAT_BIT) && (trie[u].flag |= trie_t::PAT_BIT, u >= seed_u_max)) break; // trie[u].flag |= trie_t::PAT_BIT;
              }
              ti_prev = ti;
            }
            cps.clear (); cpos.resize (1); mpos.resize (1); fpos.resize (1); fss.clear ();
          }
        std::fclose (fp);
        trie.clear_map ();
        for (size_t i (0), u_end (trie.size ()); i < u_end; ++i) trie[i].id = -1;
        for (size_t i = 0; i < seeds.size (); ++i) {
          const int u (seeds[i].first), sf (trie[u].id);
          if (sf < 0 || ti2c[_fbag.val (seeds[i].second)] > ti2c[_fbag.val (sf)])
            trie[u].id = seeds[i].second;
        }
      }
      // 3. aggregate samples by trie node and prune redundant longer patterns
      std::fprintf (stderr, "done; %ld nodes\npruning patterns...", trie.size ());
      if (! samples.empty ())
        std::sort (&samples[0].r, &samples[0].r + samples.size ()); // slow
      std::vector <uint8_t> blen (trie.size (), 0);
      _ccnt.resize (CP_MAX + 1 + _tbag.size (), 0);
      _pi2info.push_back (pattern_info_t (0, -1, -1, 0, 0, unk_fi));
      int us[1 << PAT_BITS];
      std::vector <int> sfis;
      for (int u (0), idx (0), u_end (trie.size ()), s_end (samples.size ()); u < u_end; ++u) {
        const int sfi (trie[u].id), cp (trie[u].label), par (u ? trie[u].parent : 0), anc (trie[par].id >= 0 ? par : -1 - trie[par].id), beg (idx);
        trie[u].id = u ? -1 : 0;
        if (u) blen[u] = blen[par] + 1 + (cp > 0xffff) + (cp > 0x7ff) + (cp > 0x7f);
        while (idx < s_end && samples[idx].u == u) ++idx;
        int pos (0), c0 (-1), shift (blen[u]), fi (sfi), count (0);
        if (beg < idx && u) {
          sfis.assign (&samples[0] + beg, &samples[0] + idx);
          std::sort (sfis.begin (), sfis.end ());
          _best_sfi (&sfis[0], &sfis[0] + sfis.size (), shift, fi, count);
        }
        if (beg < idx ? u : sfi >= 0)
          _register_pattern (trie, u, anc, &blen[0], c0, pos, us, count, -1, shift, fi, cp2t);
        for (int p = beg, q = beg; p < idx; p = q) {
          const int ti_prev = samples[p].ti_prev;
          while (q < idx && samples[q].ti_prev == ti_prev) ++q;
          _best_sfi (&samples[0] + p, &samples[0] + q, shift, fi, count);
          _register_pattern (trie, u, anc, &blen[0], c0, pos, us, count, ti_prev, shift, fi, cp2t);
        }
        if (trie[u].id < 0) trie[u].id = -1 - anc;
      }
      std::fprintf (stderr, "done; %ld patterns\n", _pi2info.size ());
    }
    void write_patterns (const std::string& m) { // output compiled patterns
      std::fprintf (stderr, "building DA trie from patterns..");
      std::vector <std::pair <uint32_t, int> > order;
      for (int i (1), end (_ccnt.size ()); i < end; ++i)
        if (_ccnt[i]) order.push_back (std::make_pair (_ccnt[i], i));
      ERR_IF (order.size () >= (1u << KEY_BITS), "increase KEY_BITS for %ld keys\n", order.size ());
      std::sort (order.rbegin (), order.rend ());
      std::vector <uint16_t> cp2i (_ccnt.size (), 0);
      for (size_t i = 0; i < order.size (); ++i) cp2i[order[i].second] = i + 1;
      _write_array (&cp2i[0], CP_MAX + 2, m + ".cp2i");
      ccedar::da_builder <KEY_BITS> da;
      std::vector <uint64_t> p2v (_pi2info.size ());
      std::vector <int> offsets (_fbag.size (), -1);
      const uint16_t* const t2i = &cp2i[CP_MAX + 1];
      const int ti_max = *std::max_element (t2i, t2i + _tbag.size ());
      FILE *fp (std::fopen (m.c_str (), "w")), *fs_fp (std::fopen ((m + ".fs").c_str (), "wb"));
      std::setvbuf (fp, 0, _IOFBF, 1 << 20);
      std::setvbuf (fs_fp, 0, _IOFBF, 1 << 20);
      std::sort (_pi2info.rbegin (), _pi2info.rend ());
      for (size_t pi (0), w (0); pi < _pi2info.size (); ++pi) {
        const pattern_info_t& i = _pi2info[pi];
        const char *i_c (i.c >= 0 ? &_cbag[i.c] : ""), *fs = _fbag.key (i.fi);
        const int ti (_fbag.val (i.fi)), ts_len (_tbag.len (ti)), ts_len_prev (i.ti_prev == -1 ? 1 : _tbag.len (i.ti_prev)), fs_len (_fbag.len (i.fi));
        std::fprintf (fp, "%d\t%s%.*s\t%d%.*s", i.cnt, i_c, ts_len_prev, i.ti_prev == -1 ? "\t" : _tbag.key (i.ti_prev), i.shift, fs_len, fs); // slow
        if (offsets[i.fi] == -1) offsets[i.fi] = w, w += std::fwrite (fs, 1, fs_len, fs_fp);
        p2v[pi] = pattern_value_t (i.shift, t2i[ti], ts_len, fs_len, i.ct, offsets[i.fi]).r;
        int pv[1 << PAT_BITS], j (0);
        for (const char* c = i_c; *c;) pv[j++] = cp2i[byte2cp (&c)];
        if (i.ti_prev != -1) pv[j++] = t2i[i.ti_prev];
        da.add (&pv[0], j, i.cnt) = pi;
      }
      std::fclose (fp);
      for (int i = 0; i < 128; ++i) std::fputc (0, fs_fp); // padding
      std::fclose (fs_fp);
      da.build (&p2v[0], ti_max);
      _write_array (da.array (), da.size (), m + ".da");
      std::fprintf (stderr, "done.\n");
    }
  private:
    feat_map_t _tbag, _fbag;
    std::vector <char> _cbag;
    std::vector <pattern_info_t> _pi2info;
    std::vector <uint32_t> _ccnt;
    static const char* _strchr_n (const char* p, int c, int n)
    { for (; *p; ++p) if (*p == c && --n == 0) break; return p; }
    static void _add_seed (trie_t& trie, std::vector <std::pair <int, int> >& seeds, int u, int fi, uint8_t flag) {
      if ((flag & trie_t::DICT_BIT) || ! (trie[u].flag & trie_t::PAT_BIT)) {
        trie[u].flag |= flag;
        seeds.push_back (std::make_pair (u, fi));
      }
    }
    template <typename T>
    void _write_array (const T* const data, size_t size, const std::string& fn) {
      FILE* fp = std::fopen (fn.c_str (), "wb");
      ERR_IF (! fp || std::fwrite (data, sizeof (T), size, fp) != size, "cannot write to %s", fn.c_str ());
      std::fclose (fp);
    }
    int _register_fs (const char* fs, size_t len = 0, int ti = -1) {
      const size_t fi = _fbag.to_i (fs, len ? len : std::strlen (fs), ti);
      ERR_IF (fi >> 21, "too many features (%ld)\n", fi);
      if (_fbag.val (fi) < 0) {
        const int t = _tbag.to_i (fs, _strchr_n (fs, ',', NUM_POS_FIELD) - fs);
        ERR_IF (t >> 11, "too many POS tags (%d)\n", t);
        _fbag.val (fi) = t;
      }
      return fi;
    }
    template <typename T>
    static void _best_sfi (const T* p, const T* e, int& shift, int& fi, int& count) { // common shift -> common fi
      for (int s_ (-1), cnt (0), fi_ (0), cnt_ (0), max_cnt (-1); p < e;) {
        const int sfi (*p), s (sfi >> 21);
        const T* q = p;
        while (p < e && *p == sfi) ++p;
        const int c = p - q;
        if (s != s_) s_ = s, cnt = fi_ = cnt_ = 0;
        if (c > cnt_) cnt_ = c, fi_ = sfi & ((1u << 21) - 1);
        if ((cnt += c) >= max_cnt) max_cnt = cnt, shift = s, fi = fi_, count = cnt_;
      }
    }
    void _register_pattern (trie_t& trie, int u, int anc, const uint8_t* blen, int& c0, int& pos, int* us, int count, int ti_prev, int shift, int fi, const std::vector <char>& cp2t) {
      int id = trie[u].id >= 0 && _pi2info[trie[u].id].ti_prev == -1 ? trie[u].id : -1;
      if (id < 0 && blen[u] > shift)
        for (int u_ (anc), p (0); u_ && blen[u_] >= shift && id < 0; p = trie[u_].parent, u_ = trie[p].id >= 0 ? p : -1 - trie[p].id) {
          const int q0 = trie[u_].id, c_ = _pi2info[q0].c, def_id = _pi2info[q0].ti_prev == -1 ? q0 : -1;
          if (ti_prev != -1)
            for (size_t k = q0 + (def_id >= 0); k < _pi2info.size () && _pi2info[k].c == c_; ++k)
              if (_pi2info[k].ti_prev == ti_prev) { id = k; break; }
          if (id < 0) id = def_id;
        }
      if (id >= 0 && shift == _pi2info[id].shift && fi == _pi2info[id].fi) return;
      if (c0 == -1 && u) {
        for (int u_ = u; u_; u_ = trie[u_].parent) us[pos++] = u_;
        _cbag.resize ((c0 = _cbag.size ()) + blen[u] + 1);
        for (int i (pos - 1), l (0); i >= 0; --i)
          l += cp2byte (trie[us[i]].label, &_cbag[c0 + l]);
      }
      int ct (shift ? ANY : OTHER);
      for (int i = 0; i < pos; ++i) {
        const int cp = trie[us[i]].label;
        _ccnt[cp] += count + ! _ccnt[cp];
        if (blen[us[i]] <= shift) ct &= cp2t[cp];
      }
      if (ti_prev != -1) (_ccnt[CP_MAX + 1 + ti_prev] += count) |= 1u << 31;
      _pi2info.push_back (pattern_info_t (count, c0, ti_prev, shift, ct, fi));
      if (trie[u].id < 0) trie[u].id = _pi2info.size () - 1;
    }
  };
}

int main (int argc, char** argv) {
  std::string m;
  std::vector <std::string> dict;
  for (int opt = 0; (opt = getopt (argc, argv, "m:d:u:")) != -1;) // options
    if      (opt == 'm') m.assign (optarg).append ("/patterns");
    else if (opt == 'd') dict.insert (dict.begin (), optarg);
    else if (opt == 'u') dict.push_back (optarg);
  if (optind == argc || m.empty ()) errx (1, "Extract patterns for Jagger from dictionary and training data\nCopyright (c) 2023-present Naoki Yoshinaga. All rights reserved.\n\nUsage: %s [OPTIONS] TRAIN_FILE\n\nOptions:\n  -m DIR      Directory to store patterns\n  -d FILE     Dictionary file in CSV format\n  -u FILE     User-defined dictionary file in CSV format\n", argv[0]);
  jagger::pattern_builder builder;
  builder.extract_patterns (argv[optind], dict);
  builder.write_patterns (m);
}
