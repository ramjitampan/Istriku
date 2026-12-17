#!/bin/bash
set -eu
dir=$(dirname "$0")
tmp=$(mktemp -d)
trap 'kill ${mock:-} ${engine:-} 2>/dev/null || true; rm -rf "$tmp"' EXIT
perl "$dir/mock.pl" >"$tmp/port" &
mock=$!
for i in {1..100}; do [[ -s $tmp/port ]] && break; sleep .02; done
port=$(cat "$tmp/port")
test -n "$port"
sed "s/11434/$port/;s|memory.db|$tmp/test.db|" "$dir/../../config/config.json" >"$tmp/cfg"
run() { "$1" "$tmp/cfg" --stdio; }
printf '/ingat nama Batal\n/tidak\n/ingat nama Hana\n/ya\n/sesi satu\nHalo\nLagi\nRusak\n' | run "$1" >"$tmp/out"
wait "$mock"
unset mock
cat "$tmp/out"
test "$(grep -c '"done"' "$tmp/out")" = 2
! grep -q RAHASIA "$tmp/out"
printf '/riwayat\n/sesi satu\n/memori\nOffline\n' | run "$1" >"$tmp/reload"
cat "$tmp/reload"
grep -Fq '"history":[]' "$tmp/reload"
grep -Fq 'Halo dunia' "$tmp/reload"
grep -q 'Hana' "$tmp/reload"
grep -q 'Ollama:' "$tmp/reload"
! grep -Eq 'Rusak|Batal|RAHASIA' "$tmp/reload"
"$1" "$tmp/cfg" 2>"$tmp/log" &
engine=$!
for i in {1..100}; do grep -q siap "$tmp/log" && break; sleep .02; done
grep siap "$tmp/log"
perl -MSocket -e 'socket(S,AF_UNIX,SOCK_STREAM,0) or die; connect(S,sockaddr_un("\0yukihana-$<")) or die; syswrite(S,"/sesi satu\n"); alarm 3; die unless <S> =~ /Halo dunia/'
grep VmRSS /proc/$engine/status
kill -TERM "$engine"
wait "$engine"
unset engine
