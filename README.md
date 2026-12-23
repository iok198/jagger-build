# Jagger build

Builds the Japanese morphological analyzer [Jagger](https://www.tkl.iis.u-tokyo.ac.jp/~ynaga/jagger/index.en.html) using the zig build system.

# Install

Build jagger using [KWDLC](https://github.com/ku-nlp/KWDLC) as the default corpus and mecab-jumandic as the default dictionary.

```sh
zig build train_jagger
```

# Run

```sh
echo "こんにちは" | zig build jagger
```
