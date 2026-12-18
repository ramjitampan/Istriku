#!/bin/bash
set -eu
set -o pipefail
tmp=$(mktemp -d)
trap 'if [[ -n ${pid:-} ]]; then kill "$pid" 2>/dev/null || true; wait "$pid" || true; fi; rm -rf "$tmp"' EXIT
export OLLAMA_MODELS=/mnt/Hamonangan/modelsAI/Ollama
export OLLAMA_HOST=127.0.0.1:11578 OLLAMA_NO_CLOUD=1 HOME="$tmp"
if [[ ${1:-} == regression ]]; then export OLLAMA_FLASH_ATTENTION=1 OLLAMA_KV_CACHE_TYPE=q8_0; fi
ollama serve >"$tmp/log" 2>&1 &
pid=$!
for i in {1..50}; do
  kill -0 "$pid" || { tail "$tmp/log"; exit 1; }
  if curl -fs "http://$OLLAMA_HOST/api/tags" | grep -q 'qwen3:4b'; then break; fi
  sleep .2
done
kill -0 "$pid"
curl -fsS "http://$OLLAMA_HOST/api/tags" | grep -q "qwen3:4b"
sed "s/11434/11578/;s|memory.db|$tmp/test.db|;s/2m/0s/" config/config.json > "$tmp/config"
if [[ ${1:-} == regression ]]; then
  export YUKI_INFERENCE_STATS=1
  mkdir "$tmp/files"
  sed "s|11434|11578|;s|memory.db|$tmp/test.db|;s|\"workspace\":\"workspace\"|\"workspace\":\"$tmp/files\"|" config/config.json > "$tmp/config"
  run() {
    printf '%s\n' "$@" | build-v2/yukihana "$tmp/config" --stdio | tee "$tmp/events"
  }
  check() {
    perl -MJSON::PP -e '
      my ($tool,$regex)=@ARGV; my ($ok,$done,$text)=(0,0,"");
      while (<STDIN>) {
        my $e=decode_json($_);
        die "error" if $e->{event} eq "error";
        ++$ok if $e->{event} eq "tool" && $e->{ok} && $e->{tool} eq $tool;
        $text.=$e->{text} if $e->{event} eq "delta";
        ++$done if $e->{event} eq "done";
      }
      die "unexpected response: $text" unless $done==1 && $text =~ /$regex/i && (!$tool || $ok==1);
    ' "$1" "$2" < "$tmp/events"
  }
  failed=0
  run '/ingat kode SAKURA-7291' '/ya'
  grep -q '"saved":true' "$tmp/events"
  run 'Apa nilai kode milikku? Jawab hanya nilainya.'
  check '' 'SAKURA-7291' || failed=1
  run 'Berapa RAM yang tersedia?'
  check system_info 'tersedia [0-9]+ MiB' || failed=1
  if grep -q SAKURA "$tmp/events"; then failed=1; fi
  run '/sesi kedua' 'Berapa RAM yang tersedia sekarang?'
  check system_info 'tersedia [0-9]+ MiB' || failed=1
  run '/sesi matematika' 'Hitung 137 * 29'
  check calculator '3973' || failed=1
  run '/sesi file' 'Buat file uji.txt berisi halo'
  check create_file 'uji.txt' || failed=1
  [[ -f "$tmp/files/uji.txt" && $(cat "$tmp/files/uji.txt") == halo ]] || failed=1
  run '/sesi chat' 'Balas hanya dengan kata KENARI.' 'Ulangi kata tadi.'
  perl -MJSON::PP -ne '$j=decode_json($_); $x.=$j->{text}; if ($j->{event} eq "done"){die unless $x=~/kenari/i; $x=""; ++$n} END{die unless $n==2}' "$tmp/events" || failed=1
  exit "$failed"
fi
if [[ ${1:-} == tools ]]; then
  echo "Gunakan tool calculator untuk menghitung 137 * 29. Jawab singkat dalam bahasa Indonesia dengan angka tanpa pemisah." | build-v2/yukihana "$tmp/config" --stdio | tee "$tmp/result"
  perl -MJSON::PP -ne '$j=decode_json($_); $ok++ if $j->{tool} eq "calculator" && $j->{ok}; $x.=$j->{text}; $done++ if $j->{event} eq "done"; END {die unless $ok==1 && $done==1 && $x =~ /3973/}' "$tmp/result"
  exit 0
fi
echo 'Sapa aku dalam bahasa Indonesia. Awali dengan Selamat pagi dan tanyakan kabarku.' | build-v2/yukihana "$tmp/config" --stdio | tee "$tmp/result"
grep -q '"done"' "$tmp/result" || { tail "$tmp/log"; exit 1; }
perl -MJSON::PP -ne '$x.=decode_json($_)->{text}; END {die unless $x =~ /^\s*Selamat pagi\b/i && length($x)<500 && $x !~ /<\/?think>/i}' "$tmp/result"
