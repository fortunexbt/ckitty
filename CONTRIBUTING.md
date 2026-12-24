# Contributing

You need a C11 compiler, make and Python 3 for the terminal tests.

```sh
make check      # build, core tests, command line, a live session, hooks in real shells
make sanitize   # the same core and command line under ASan and UBSan
make fuzz       # a million mangled state files, cat codes and key presses
```

- The core in `src/` takes time, randomness and size as arguments. Keep it that way: it is why a day can be simulated in
  a test and why the browser runs the same code.
- A seed is a promise. `ckitty --seed 123` and `?seed=123` have to keep drawing the cat they draw today.
- If you change how a signal moves, run `make readable`. It fails when the simulated eye can no longer tell them apart.
- For a change you can see, give the seed and the command that shows it.

For bugs, send the operating system, terminal, size, and the command. If it is about memory, send `make sanitize`.
