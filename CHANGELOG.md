# Changelog

All notable changes to ckitty are documented here. The project follows
[Semantic Versioning](https://semver.org/).

## 2.0.1

2.0.0 was tagged but its release never built, so this is the first 2.x release.

- The installer runs only the core and command line tests, which don't depend on timing or on which shells you have.
- The test terminal answers when a shell asks what it is. fish 4.9 waits up to 10 seconds for that and takes no input
  meanwhile, which failed the macOS build. The fish hook itself hasn't changed.

## 2.0.0

Rewritten. The cat is now a posed figure with weight, its own drives and a coat worked out from genes, and it reports on
your shells.

- Five signals with five movements: quiet, working, stuck, failing, waiting. `ckitty --show SIGNAL` plays one.
- Hooks for zsh, bash, fish, git and Claude Code. They pass on a start, an exit status, a duration and a process number.
- Stuck is learned from how long your own commands take.
- A model of peripheral vision that scores how well the movements can be told apart, in `make measure` and in CI.
- `--day`, `--line`, `--once`, `--card`, `--litter`, `--adopt`, `--name`, `--still`. State in one small text file.
- Cats have a 13 character code as well as a seed. The same seed draws a different cat than 1.x did.
- ncurses is gone. It needs a C compiler and nothing else.
- Removed: `--theme`, `--rainbow`, `--live`, `--message`, `--infinite`, `--screensaver` and their short forms.
- New page, running the same C as WebAssembly. xterm.js is gone.

## 1.1.0 — 2026-09-08

- Redraw all four poses with broad feline faces, rounded haunches, paired paws, and short curved tails; lower the walking and playing silhouettes and curl up the sleeping kitty.
- Add warm amber, moon, and forest palettes with 256-color and eight-color support, respecting `--ascii` and `NO_COLOR`.
- Refine the terminal scene with stable ambient twinkles and a compact interface that adapts to window size.
- Add direct pose shortcuts, pause/resume, palette cycling, and an in-app help overlay that temporarily pauses the scene.
- Add `--quiet` and an interface visibility toggle for a calmer terminal companion.
- Preserve deterministic, ANSI-free `--dump` output across themes.
- Keep tails connected, whiskers clear of the body, toys distinct, and birds visible between animation frames.
- Fit help into compact panes and keep compact animation and screensaver replacements responsive at slow reveal speeds.
- Render Unicode messages within their display-column limit, with a safe fallback outside UTF-8 locales.

## 1.0.0 — 2026-07-16

- Ship the canonical C11 and ncurses implementation.
- Add deterministic `--dump`, `--seed`, and `--frame` rendering for scripts and tests.
- Add animated poses, resize-safe layout, color detection, and `NO_COLOR` support.
- Add the no-sudo installer, CLI/core/resize tests, and sanitizer checks.
- Add reproducible demo generation and the animated README gallery.
