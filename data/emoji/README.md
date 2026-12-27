# Emoji & Symbols

`emoji.tsv` is made by `tools/gen-emoji.py` from

- Unicode Emoji 18.0, `emoji-test.txt` (Arch package `unicode-emoji` 18.0.0): which emoji there are, their order, groups and skin tones
- Unicode CLDR 49, `common/annotations/en.xml` and `common/annotationsDerived/en.xml`
  (github.com/unicode-org/cldr, tag `release-49`): English keywords

Both are (c) Unicode, Inc. under the Unicode License v3, `LICENSE.txt`, which is installed next to the data. There are no pictures
here: the viewer draws with the emoji font fontconfig names (Noto Color Emoji on Arch).
