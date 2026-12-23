#!/bin/sh
# Proves a release's Linux archive (BRIEF-S7-16, design section 20) on the machine it is run on:
#
#   sh packaging/prove_archive.sh <archive> [--offline]
#
# unpacks it into a clean directory, whose name has a space in it, and there, printing a line for each step,
#
#   1. asks each program its version, which must be the one in the archive's name;
#   2. runs `validate` and `test` on the three examples;
#   3. plays the stage-one scene's test case through the client, with --scripted: what it prints must be
#      tests/acceptance/expected_client_gate_guard.txt, beside this script's directory in the repository;
#   4. starts the relay on the same test case and fetches its page through a player's link;
#   5. unless --offline is given, runs `check-key` with a key that is wrong on purpose, which the provider must
#      refuse with a 401. It costs nothing, and shows that HTTPS works from the archive.
#
# It stops at the first step that fails, with exit code 1; 2 is a mistake in the command line. It takes what a
# player of the archive has, libcurl included, and curl or wget for step 4. No step but 5 reaches beyond this
# machine, and ANTHROPIC_API_KEY is never read. packaging/prove_archive.ps1 does the same on Windows.
set -eu

usage() {
    echo "usage: sh packaging/prove_archive.sh <archive>.tar.gz [--offline]" >&2
    exit 2
}

archive=
offline=no
for argument in "$@"; do
    case $argument in
        --offline) offline=yes ;;
        -*) usage ;;
        *) [ -z "$archive" ] || usage; archive=$argument ;;
    esac
done
[ -f "$archive" ] || usage
archive=$(cd "$(dirname "$archive")" && pwd)/$(basename "$archive")
name=$(basename "$archive" .tar.gz)
version=${name#mythosline-}
version=${version%-linux-*}
expected=$(cd "$(dirname "$0")/../tests/acceptance" && pwd)/expected_client_gate_guard.txt
unset ANTHROPIC_API_KEY

relay=
work=$(mktemp -d "${TMPDIR:-/tmp}/mythosline proof.XXXXXX")
clean_up() {
    [ -z "$relay" ] || kill "$relay" 2>/dev/null || :
    rm -rf "$work"
}
trap clean_up EXIT
trap 'exit 1' HUP INT TERM
cd "$work"
: > out
: > err

# fail <what>: says what failed, with what the last program printed.
fail() {
    echo "FAILED: $1" >&2
    echo "--- standard output ---" >&2
    cat out >&2
    echo "--- standard error ---" >&2
    cat err >&2
    exit 1
}

mkdir unpacked
tar -xzf "$archive" -C unpacked
[ "$(ls -A unpacked)" = "$name" ] || fail "the archive holds something but the directory $name"
bin=$work/unpacked/$name/bin
share=$work/unpacked/$name/share/mythosline
scene=$share/examples/v5_sample/scenes/tests/gate_guard.toml
echo "unpacked $name"

# 1. The versions.
for program in mythosline mythosline-client mythosline-relay; do
    "$bin/$program" --version > out 2> err || fail "$program --version"
    said=$(cat out)
    case $program/$said in
        mythosline/"mythosline $version (protocol "[0-9]*", save format "[0-9]*")") ;;
        mythosline-*/"$program $version") ;;
        *) fail "$program --version does not say version $version" ;;
    esac
    echo "$said"
done

# 2. The examples.
for example in v5_starter v5_sample v5_coterie; do
    for command in validate test; do
        "$bin/mythosline" "$command" "$share/examples/$example" > out 2> err || fail "$command $example"
        echo "$command $example: $(tail -n 1 out)"
    done
done

# 3. A scene through the client.
echo "I show Marcus the Prince's seal on my letter and ask him, politely, to let me through." > line
"$bin/mythosline-client" "$bin/mythosline" "$share/examples/v5_sample" --scripted "$scene" < line > out 2> err ||
    fail "the client"
cmp out "$expected" >&2 || fail "the client did not print what $expected holds"
echo "the client played the scene: $(tail -n 1 out)"

# 4. The relay. It runs until its host, who types into the pipe, types /quit.
mkfifo host
"$bin/mythosline-relay" --port 0 "$bin/mythosline" "$share/examples/v5_sample" --scripted "$scene" \
    < host > out 2> err &
relay=$!
exec 3> host
waited=0
until grep -q '^character\.player http' out; do
    kill -0 "$relay" 2> /dev/null || fail "the relay stopped before it printed a link"
    [ "$waited" -lt 30 ] || fail "the relay printed no link in 30 seconds"
    waited=$((waited + 1))
    sleep 1
done
link=$(sed -n 's/^character\.player //p' out)
if command -v curl > /dev/null; then
    curl -fsS --noproxy '*' -o page "$link" || fail "the relay's page cannot be fetched"
elif command -v wget > /dev/null; then
    wget -q --no-proxy -O page "$link" || fail "the relay's page cannot be fetched"
else
    fail "this step needs curl or wget, to fetch the relay's page"
fi
cmp page "$share/page.html" >&2 || fail "the page the relay served is not the archive's page.html"
echo /quit >&3
exec 3>&-
wait "$relay" || { relay=; fail "the relay did not stop with exit code 0"; }
relay=
echo "the relay served its page: $(wc -c < page) bytes"

# 5. A key that is wrong on purpose, for this one command.
if [ "$offline" = yes ]; then
    echo "check-key: left out (--offline)"
else
    code=0
    ANTHROPIC_API_KEY=not-a-real-key "$bin/mythosline" check-key > out 2> err || code=$?
    said=$(cat out)
    case $code/$said in
        1/"refused: Anthropic API error 401: "*) ;;
        *) fail "check-key with a wrong key was not refused by the provider (exit code $code)" ;;
    esac
    echo "check-key with a wrong key: $said"
fi
echo "$name is proven on this machine"
