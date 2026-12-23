#!/bin/sh
# The command line, checked from outside with a throwaway state file.
set -eu

ck=$1
dir=$(mktemp -d)
trap 'rm -rf "$dir"' EXIT
export CKITTY_STATE="$dir/deep/er/cat"
unset CKITTY_SHELL CKITTY_OUTER NO_COLOR
me=$$

say() { echo "test_cli: $1" >&2; exit 1; }
has() { printf '%s\n' "$1" | grep -F -- "$2" >/dev/null || say "expected \"$2\" in: $1"; }
refuses() { if "$ck" "$@" >/dev/null 2>&1; then say "accepted: $*"; fi; }

[ "$("$ck" --version)" = 'ckitty 2.0.0' ] || say version
has "$("$ck" --help)" 'ckitty --hook'

# The same cat draws the same way every time, and old flags still work.
a=$("$ck" --dump --seed 123 --pose sit --frame 0)
[ "$a" = "$("$ck" --dump -s 123 sit)" ] || say 'dump is not repeatable'
for pose in sit sleep play walk; do [ -n "$("$ck" --dump --seed 5 "$pose")" ] || say "empty $pose"; done
case $("$ck" --dump --seed 5 --ascii | LC_ALL=C tr -d ' -~\n') in '') ;; *) say '--ascii is not ASCII' ;; esac
refuses --seed -1; refuses --seed 4294967296; refuses --pose fly; refuses --frame x; refuses --wat; refuses --show happy; refuses --hook csh

# Nobody lives here until somebody calls.
if "$ck" --day >/dev/null; then say 'a cat before there was one'; fi
[ -z "$("$ck" --line)" ] || say 'a prompt before there was a cat'
"$ck" --adopt 31 >/dev/null
[ "$(stat -c %a "$CKITTY_STATE" 2>/dev/null || stat -f %Lp "$CKITTY_STATE")" = 600 ] || say 'state file is readable by others'
"$ck" --name Miso >/dev/null
has "$("$ck" --day)" Miso
has "$("$ck" --card 31)" 'cat code'
refuses --name ''

# Two failures in a row in this very shell.
for _ in 1 2; do "$ck" --note start $me; "$ck" --note 1 0.4 $me; done
has "$("$ck" --day)" 'failing over and over'
"$ck" --note start $me; "$ck" --note 0 0.4 $me
if "$ck" --day | grep -q failing; then say 'still failing after a success'; fi
"$ck" --note wait $me
has "$("$ck" --day)" 'waiting for you'
# The end of something nobody saw start is not recorded.
before=$(grep '^took' "$CKITTY_STATE"); "$ck" --note bye $me; "$ck" --note 0 5000 $me
[ "$before" = "$(grep '^took' "$CKITTY_STATE")" ] || say 'recorded an end without a start'
# An agent inside a shell: the shell is only waiting for it.
sleep 30 & agent=$!
"$ck" --note start $me
CKITTY_SHELL=$me "$ck" --note start $agent
[ "$(grep -c '^shell ' "$CKITTY_STATE")" = 1 ] || say 'counted the shell around the agent'
kill $agent; wait $agent 2>/dev/null || :
if "$ck" --day | grep -q shell; then say 'counted a dead process'; fi
refuses --note; refuses --note 300 1; refuses --note 0 -1; refuses --note start; refuses --note start x; refuses --note wait 0

# Nothing but words and numbers in the file, and small.
[ "$(wc -c < "$CKITTY_STATE")" -lt 1000 ] || say 'state file grew'
if LC_ALL=C grep -v '^[a-z-]* [A-Za-z0-9 .]*$' "$CKITTY_STATE" >/dev/null; then say 'odd line in the state file'; fi

# Fifty hooks at once lose nothing.
"$ck" --adopt 31 >/dev/null
i=0; while [ $i -lt 50 ]; do "$ck" --note 0 1 & i=$((i + 1)); done; wait
[ "$(sed -n 's/^ok //p' "$CKITTY_STATE")" = 50 ] || say "lost a note: $(grep '^ok ' "$CKITTY_STATE")"

# A file that is not ours is left alone.
echo 'my notes' > "$CKITTY_STATE"
if "$ck" --note 0 1; then say 'wrote over a foreign file'; fi
[ "$(cat "$CKITTY_STATE")" = 'my notes' ] || say 'damaged a foreign file'
"$ck" --forget >/dev/null; [ ! -e "$CKITTY_STATE" ] || say 'forget kept the file'

has "$("$ck" --litter 1 4)" queen
if out=$("$ck" --litter 1 2 2>&1); then say 'two queens had kittens'; fi
has "$out" 'next tom is'
for shell in zsh bash fish git claude; do [ -n "$("$ck" --hook $shell)" ] || say "no $shell hook"; done
if command -v python3 >/dev/null; then "$ck" --hook claude | python3 -c 'import json,sys; json.load(sys.stdin)' || say 'claude hook is not JSON'; fi
echo "command line: ok"
