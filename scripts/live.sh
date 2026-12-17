#!/bin/bash
set -eu
set -o pipefail
tmp=$(mktemp -d)
trap 'if [[ -n ${pid:-} ]]; then kill "$pid" 2>/dev/null || true; wait "$pid" || true; fi; rm -rf "$tmp"' EXIT
export OLLAMA_MODELS=/mnt/Hamonangan/modelsAI/Ollama
export OLLAMA_HOST=127.0.0.1:11578 OLLAMA_NO_CLOUD=1 HOME="$tmp"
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
echo 'Sapa aku dalam bahasa Indonesia. Awali dengan Selamat pagi dan tanyakan kabarku.' | build-v2/yukihana "$tmp/config" --stdio | tee "$tmp/result"
grep -q '"done"' "$tmp/result" || { tail "$tmp/log"; exit 1; }
perl -MJSON::PP -ne '$x.=decode_json($_)->{text}; END {die unless $x =~ /^\s*Selamat pagi\b/i && length($x)<500 && $x !~ /<\/?think>/i}' "$tmp/result"
