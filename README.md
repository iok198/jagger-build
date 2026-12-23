# Jagger build

Builds the Japanese morphological analyzer [Jagger](https://www.tkl.iis.u-tokyo.ac.jp/~ynaga/jagger/index.en.html) using the zig build system.

# Install

Build jagger using [KWDLC](https://github.com/ku-nlp/KWDLC) as the default corpus and mecab-jumandic as the default dictionary.

```sh
zig build
```

# Run

```sh
echo "こんにちは" | zig build jagger
```

# Options

```
Steps:
  install (default)            Copy build artifacts to prefix path
  train_jagger                 Run the training step for jagger
  jagger                       Call jagger

Project-Specific Options:
  -Ddict=[lazy_path]           Path of mecab-jumandic compatable dictionary
  -Dcorpus=[enum]              Type of corpus
                                 Supported Values:
                                   kwdlc
                                   kyoto
                                   custom
  -Dcorpus-path=[lazy_path]    Path to corpus
```
