#!/bin/bash

mkdir -p out/lib/jagger/model/kwdlc

cat KWDLC/knp/*/*.knp | python3 tools/juman2jagger.py ./out/lib/jagger/model/kwdlc/train.JAG
fd . -e "csv" mecab-jumandic-7.0-20130310 | sort | xargs cat > ./out/lib/jagger/model/kwdlc/dict

zig build --prefix ./out
./out/bin/train_jagger -m ./out/lib/jagger/model/kwdlc/ -d ./out/lib/jagger/model/kwdlc/dict ./out/lib/jagger/model/kwdlc/train.JAG
