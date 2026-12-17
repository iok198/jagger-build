// Jagger -- C++ implementation of Pattern-based Japanese Morphological Analyzer
//  $Id: jagger.cc 2217 2026-12-03 13:00:32Z ynaga $
// Copyright (c) 2022-present Naoki Yoshinaga <ynaga@iis.u-tokyo.ac.jp>
#include <jagger.h>

namespace jagger {
  struct tagger {
    ~tagger () { for (size_t i = 0; i < _m.size (); ++i) ::munmap (_m[i].first, _m[i].second); }
    void read_model (const std::string& m) { // read patterns
      _da   = ccedar::char_da (_read_array (m + ".da"));
      _cp2i = static_cast <uint16_t*> (_read_array (m + ".cp2i"));
      _fs   = static_cast <char*>     (_read_array (m + ".fs"));
    }
    template <bool TAGGING, bool TTY>
    __attribute__((flatten)) void run () const {
      pattern_value_t s, s_prev (0, _cp2i[CP_MAX + 1]); // BOS
      simple_writer writer;
      for (simple_reader reader; *reader.ptr ();) {
        if (*reader.ptr () == '\n') { // EOS
          if (TAGGING && s_prev.ti () != _cp2i[CP_MAX + 1]) _write_feature (writer, s_prev);
          TAGGING ? writer.write <4> ("EOS\n") : writer.write <1> ("\n");
          if (TTY) writer.flush (); // line buffering
          s_prev.ti (_cp2i[CP_MAX + 1]);
          s.shift (1);
        } else {
          s.r = _da.longest_pattern_match (reader.ptr (), s_prev.ti (), _cp2i);
          s.shift (s.shift () ? s.shift () : u8_len (*reader.ptr ())); // cmov
          s.concat (0);
          if (s_prev.ti () != _cp2i[CP_MAX + 1]) {
            const bool concat = (s_prev.ct () & s.ct ()) && // char type mismatch
                                (s_prev.ct () != KANA || s_prev.shift () + s.shift () < 18);
            s.concat (concat);
            if (! concat) // word that may concat with the future context
              TAGGING ? _write_feature (writer, s_prev) : writer.write <1> (" ");
          }
          const int sh = s.shift ();
          s_prev = s;
#define W(n) if (__builtin_expect (sh == n, 1)) writer.write <n> (reader.ptr ()); else // faster aligned copy for common short tokens
          W(3) W(6) W(9) W(12) W(15) writer.write (reader.ptr (), sh);
#undef W
        }
        reader.advance (s.shift ());
        if (! writer.writable ((1 << FEAT_BITS) + (1 << PAT_BITS))) writer.flush ();
        if (TTY ? ! reader.readable (1) : __builtin_expect (! reader.readable (1 << PAT_BITS), 0)) reader.read (TTY ? 1 : 1 << PAT_BITS);
      }
      if (s_prev.ti () != _cp2i[CP_MAX + 1]) // force EOS for premature input
        TAGGING ? _write_feature (writer, s_prev), writer.write <4> ("EOS\n")
          : writer.write <1> ("\n");
    }
  private:
    ccedar::char_da  _da;
    const uint16_t*  _cp2i; // UTF8 char and BOS -> id
    const char*      _fs;   // feature strings
    std::vector <std::pair <void*, size_t> > _m;
    void* _read_array (const std::string& fn) {
      int fd = ::open (fn.c_str (), O_RDONLY);
      ERR_IF (fd == -1, "no such file: %s", fn.c_str ());
      const off_t size = ::lseek (fd, 0, SEEK_END); // get size
      void *data = ::mmap (0, size, PROT_READ, MAP_SHARED, fd, 0);
      ::close (fd);
      ERR_IF (data == MAP_FAILED, "mmap failed: %s", fn.c_str());
      _m.push_back (std::make_pair (data, static_cast <size_t> (size)));
      return data;
    }
    void _write_feature (simple_writer& writer, const pattern_value_t& s) const {
      s.concat () ? writer.write (&_fs[s.fs_offset ()], s.core_fs_len ()), writer.write <7> (UNK_LEMMA) // as unknown words
                  : writer.write (&_fs[s.fs_offset ()], s.fs_len ());
    }
  };
}

int main (int argc, char** argv) {
  std::string m (JAGGER_DEFAULT_MODEL "/patterns");
  bool tag = true;
  for (int opt = 0; (opt = getopt (argc, argv, "m:wh")) != -1;) // options
    if      (opt == 'm') m.assign (optarg).append ("/patterns");
    else if (opt == 'w') tag = false;
    else if (opt == 'h') errx (1, "Pattern-based Japanese Morphological Analyzer\nCopyright (c) 2023-present Naoki Yoshinaga. All rights reserved.\n\nUsage: %s [OPTIONS] < input\n\nOptions:\n  -m DIR      Directory for compiled patterns (default: \"" JAGGER_DEFAULT_MODEL "\")\n  -w          Perform only segmentation\n", argv[0]);
  jagger::tagger jagger;
  jagger.read_model (m);
  tag ? ::isatty (0) ? jagger.run <true,  true> () : jagger.run <true,  false> ()        :
        ::isatty (0) ? jagger.run <false, true> () : jagger.run <false, false> ();
}
