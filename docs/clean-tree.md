# The free source tree, and the way back and forth

This repository can never be public: Apple's files are in its history. The free one is made from it by `tools/dev/clean-tree.py`, and
`tools/dev/vm/clean-sources.py` lists what stays out. Nothing here pushes or sends anything.

## Make it

```sh
tools/dev/clean-tree.py new ~/shelf-free      # an empty folder outside this repository
```

One commit, by "Shelf Developers", in UTC. It is checked before the folder gets it, every object of its history included: Apple's files,
outlines, pictures, sounds and fonts (by content, `tools/check-free-packages.py`), this account's and the owner's names, his words from the
list below, keys and passwords, files that aren't text and that nobody has named in `BINARY`, links in the documents that lead nowhere.
`tools/dev/clean-tree.py check DIR` does the same later.

**What the check can't see:** a picture that was cut or recoloured, a symbol traced by hand, and private things in words that are on no list.
So read what is new before it goes out. The list is `~/.cache/shelf-dev/clean/private-words.txt`, one word a line, in no repository; a line
`+Name` allows somebody who commits in both. Without it only the names this computer knows by itself are looked for, and the script says so.

`README.md`, `CONTRIBUTING.md` and `.gitignore` of the free tree are kept in `packaging/clean-tree/`.

## Bring changes from there to here

A pull request over there is merged there, then:

```sh
tools/dev/clean-tree.py from-clean ~/shelf-free             # shows the commits, the files and the conflicts, changes nothing
git -C ~/shelf-free diff A B                                # it prints this line. Read the change: building and testing runs that code
tools/dev/clean-tree.py from-clean ~/shelf-free --apply     # one commit here, naming the people
```

Every file is merged line by line with what is here, so names that were replaced on the way out (`tanner` in Jarvis' tests) stay as they
are here. Did both sides change the same lines, nothing is written; `--apply --conflicts` leaves marks to solve by hand and says how to
commit. Apple's files, links, and files whose place is only in this repository are refused. Then build and test here as always.

## Bring changes from here to there

```sh
tools/dev/clean-tree.py to-clean ~/shelf-free               # shows what would change, and checks it
tools/dev/clean-tree.py to-clean ~/shelf-free --apply -m "Dock: the menu opens on the second display too"
```

One commit there: the free tree is then exactly what this repository's last commit gives. That is why from-clean comes first; as long as
something over there isn't here, to-clean refuses. It also refuses an older branch than the one it was last made from.
The message is public: say what is new for people, nothing about this computer.

## How they know what was last common

The last lines of the commits: `Shelf-Source: <commit here>` there, `Clean-Commit: <commit there>` here. Don't edit these commits, and don't squash
them away. The version counts on by itself (`tools/version.sh`): the free tree's file `VERSION` holds the build it began with.
Its numbers therefore differ from the ones here after a while; packages carry the commit as well.

## Before it is published (not done, and not by a script)

The names ([names.md](names.md)), somebody who knows this law, a last look at the whole tree by a person, and where to report bugs and security problems.
