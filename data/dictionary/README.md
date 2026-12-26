# Spotlight's dictionary

`english-wordnet-2026-plus-json.zip` is Open English WordNet 2026 Plus, unchanged, as released on 11 December 2026:
https://github.com/globalwordnet/english-wordnet/releases/download/2026-edition/english-wordnet-2026-plus-json.zip
(SHA-256 in `tools/gen-dictionary.py`, which refuses any other file).

"Plus" has the common words and a checked selection of names (countries, cities, people).

Licence: Creative Commons Attribution 4.0 (`LICENSE.md`, the Open English WordNet team), derived from Princeton WordNet
3.1 under the WordNet licence (`WNDB_License.txt`). Both allow shipping it, changed or not, when the notices go along:
the build installs `english.dict` together with `LICENSE.txt`, made of a note on what was changed and both texts.

The build (`data/CMakeLists.txt`) turns it into `english.dict`, a sorted, indexed file the shell maps into memory. WordNet has
nouns, verbs, adjectives and adverbs only: no "the", "and" or "of".

A new edition: put the zip here, change `SOURCE` and `SHA256` in `tools/gen-dictionary.py`, run `ctest -R dictionary`.
