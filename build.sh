#!/bin/bash

PREFIX=./out/lib/jagger/model/kwdlc
mkdir -p $PREFIX

cat KWDLC/knp/*/*.knp | python3 tools/juman2jagger.py $PREFIX/train.JAG
fd . -e "csv" mecab-jumandic-7.0-20130310 | sort | xargs cat > $PREFIX/dict

zig build --prefix ./out
./out/bin/train_jagger -m $PREFIX -d $PREFIX/dict $PREFIX/train.JAG
