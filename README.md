# ckitty

A cat that lives in your terminal and knows how your day is going.

[![The ckitty page: a brick wall at night with one lit window, and a black and white cat at the glass](docs/page.png)](https://ckitty.vercel.app)

Leave it open in a small pane at the edge of your screen. It watches your shells and your coding agents, and each state
has its own movement, big enough to pick up from the corner of your eye:

| Your shell is | The cat |
| --- | --- |
| quiet | keeps to itself |
| working | runs from side to side |
| stuck | chases its tail, close up |
| failing | jumps on the spot |
| waiting for you | comes to the glass and pats it |

[Try it on yourself](https://ckitty.vercel.app): the page keeps your eyes on a star, plays the cat off to the side, and
asks what it was doing.

![The five movements in a 40 by 16 terminal pane](docs/signals.png)

## Install

macOS or Linux, with a C compiler and make. Nothing else is needed.

```sh
curl -fsSL https://raw.githubusercontent.com/fortunexbt/ckitty/main/install.sh | sh -s -- --prefix "$HOME/.local"
```

It never calls `sudo`. If `~/.local/bin` is not on your `PATH`, add it. Then let the cat hear your shell:

```sh
eval "$(ckitty --hook zsh)"        # in .zshrc
eval "$(ckitty --hook bash)"       # in .bashrc, bash 4.4 or newer
ckitty --hook fish | source        # in config.fish
ckitty --hook git > .git/hooks/post-commit && chmod +x .git/hooks/post-commit
ckitty --hook claude               # settings to paste into Claude Code
```

Then run `ckitty`. Move the mouse to lead the moth, press space to pet it, `?` for the other keys, `q` to leave.

## What it knows

It hears that a command started, how it exited and how many seconds it took. The hook doesn't read the command itself or
its output, and the program has no network code. What it knows is in one text file of under a kilobyte, `~/.local/state/ckitty/cat`. `ckitty --forget` deletes it.

Stuck is learned. The cat keeps a count of how long your commands take, and calls one stuck when it has outlasted
about 95% of those that got a third as far. On made-up workloads, against fixed alarms:

| Builds of about | The cat notices after | False alarms per 1,000 commands | A fixed 5 minute alarm |
| --- | --- | --- | --- |
| 40 seconds | 1 min 31 s | 8.2 | 0.0 |
| 2 min 30 s | 6 min 3 s | 5.6 | 11.6 |
| 15 minutes | 48 min 17 s | 1.0 | 142.4 |

Failing is two or more failures in a row. Waiting means something that took over 30 seconds has finished and
nothing was typed after it, or that an agent said so. The most urgent shell wins, out of the last eight.

It doesn't look at what you ran, so an editor or a pager is just a long command to it. While one is open, that shell
counts as working and later as stuck.

## Can you really tell without looking?

@@READABLE@@

I haven't tested this on people. The percentages move with how much noise I assume in the eye, so only the comparison
between rows means much.

## The rest of the cat

- It has seven drives and does whatever it wants most. Over 720 simulated cat days it sleeps 16.0
  hours a day in 15.4 naps, eats 9.9 times, and is busiest around dawn and dusk. Failures bring it over to sit with you.
- Its coat comes from eleven real genes. Orange is on the X chromosome, so a tortoiseshell needs two different copies;
  in 60,000 random cats every tortoiseshell has two X chromosomes, and 80% of orange cats are toms.
- Two cats can have kittens, with `ckitty --litter 1 19`, or a link: `?dam=1&sire=19`.
- It fits in a prompt. `PROMPT='$(ckitty --line zsh) %~ '` in zsh, with `setopt prompt_subst`.
- `ckitty --day` prints one sentence. `ckitty --card` shows genes and drives.
- `--still` shows one pose per signal, `--ascii` or `NO_COLOR` uses letters only.

`ckitty --seed 19` visits the cat on the front page. `ckitty --adopt 19` keeps it. `ckitty --help` lists everything.

## Build and check

```sh
make && ./ckitty --show waiting
make check       # core, command line, a live session in a pseudo terminal, hooks in real shells
make sanitize    # ASan and UBSan
make fuzz        # a million mangled state files, codes and key presses
make measure     # the table above
make web         # the same C as WebAssembly, needs emscripten
```

The core never allocates memory, opens a file or reads a clock. `src/ck.h` is the whole interface.

GPL-3.0. Fonts on the page are Gasoek One, Gabarito and Sometype Mono, all under the SIL Open Font License.
