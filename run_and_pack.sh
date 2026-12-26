#!/usr/bin/env bash
set -Eeuo pipefail
trap 'echo "[HATA] Satir ${LINENO}: ${BASH_COMMAND}" >&2' ERR

BIN="./sim_app"
CONFIGS=(
  "deney1=configs/deney1.cfg"
  "deney2=configs/deney2.cfg"
  "deney3=configs/deney3.cfg"
  "deney4=configs/deney4.cfg"
  "deney5=configs/deney5.cfg"
)
TIMEOUT_SEC=90
NUM_RUNS="${1:-5}"

if ! [[ "$NUM_RUNS" =~ ^[1-9][0-9]*$ ]]; then
  echo "[HATA] Kosu sayisi pozitif tam sayi olmali (or: bash $0 5)" >&2
  exit 1
fi

for entry in "${CONFIGS[@]}"; do
  cfg="${entry#*=}"
  if [[ ! -f "$cfg" ]]; then
    echo "[HATA] Config bulunamadi: $cfg" >&2
    ls -la configs 2>/dev/null || true
    exit 1
  fi
done

STAMP="$(date +%Y%m%d_%H%M%S)"
OUT_DIR="results_opt_${STAMP}"
META_TSV="${OUT_DIR}/summary_meta.tsv"
PACK_FILE="${OUT_DIR}/rapor_analiz_paketi_opt.txt"
mkdir -p "$OUT_DIR"

echo "[DERLEME] make clean && make ..."
make clean
make 2>&1 | tee "${OUT_DIR}/build.log"

if [[ ! -x "$BIN" ]]; then
  echo "[HATA] Calistirilabilir dosya yok veya izin hatasi: $BIN" >&2
  exit 1
fi

printf "test\tdeney\trc\tsure_sn\tsatir\tbayt\tlog_yolu\n" > "$META_TSV"
fail_count=0
total_runs=0

echo "[BASLADI] ${NUM_RUNS} tur x ${#CONFIGS[@]} deney -> ${OUT_DIR}/"
for t in $(seq 1 "$NUM_RUNS"); do
  TEST_DIR="${OUT_DIR}/test${t}"
  mkdir -p "$TEST_DIR"
  for entry in "${CONFIGS[@]}"; do
    name="${entry%%=*}"
    cfg="${entry#*=}"
    log_file="${TEST_DIR}/${name}.log"
    total_runs=$((total_runs + 1))

    echo -n "[${total_runs}] test${t}/${name} ... "
    start_ts="$(date +%s)"
    rc=0
    timeout --preserve-status "${TIMEOUT_SEC}" "$BIN" --verbose "$cfg" > "$log_file" 2>&1 || rc=$?
    end_ts="$(date +%s)"
    elapsed=$((end_ts - start_ts))

    lines="$(wc -l < "$log_file" | tr -d ' ')"
    bytes="$(wc -c < "$log_file" | tr -d ' ')"
    printf "test%s\t%s\t%s\t%s\t%s\t%s\t%s\n" \
      "$t" "$name" "$rc" "$elapsed" "$lines" "$bytes" "$log_file" >> "$META_TSV"

    if (( rc != 0 || lines == 0 )); then
      fail_count=$((fail_count + 1))
      echo "SORUN (rc=${rc}, ${elapsed}s, ${lines} satir)"
    else
      echo "OK (${elapsed}s, ${lines} satir, ${bytes} B)"
    fi
  done
done

{
  echo "=========================================="
  echo "OS PROJE -O2 ANALIZ PAKETI (${STAMP})"
  echo "=========================================="
  echo "Tarih     : $(date '+%Y-%m-%d %H:%M:%S')"
  echo "Git       : $(git branch --show-current 2>/dev/null || echo ?) @ $(git rev-parse --short HEAD 2>/dev/null || echo ?)"
  echo "Governor  : $(cat /sys/devices/system/cpu/cpu0/cpufreq/scaling_governor 2>/dev/null || echo bilinmiyor)"
  echo "Derleyici : $(gcc --version | head -n 1)"
  echo "Binary    : $(ls -lh "$BIN")"
  if command -v file >/dev/null 2>&1; then
    echo "BinaryTip : $(file "$BIN")"
  fi
  echo "Kosu/Hata : ${total_runs} / ${fail_count}"
  echo ""

  if [[ -f sistem_bilgisi.txt ]]; then
    echo "=== SISTEM BILGISI OZETI ==="
    cat sistem_bilgisi.txt
    echo ""
  fi

  echo "=== DIZIN DUZENI ==="
  find Makefile README.md src docs configs -maxdepth 3 2>/dev/null | sort || true
  echo ""

  echo "=== DERLEME CIKTISI (build.log) ==="
  cat "${OUT_DIR}/build.log"
  echo ""

  echo "=== KOSU ENVANTERI (summary_meta.tsv) ==="
  cat "$META_TSV"
  echo ""

  echo "=== YAPILANDIRMA DOSYALARI ==="
  for entry in "${CONFIGS[@]}"; do
    name="${entry%%=*}"
    cfg="${entry#*=}"
    echo "--- ${name} (${cfg}) ---"
    cat "$cfg"
    echo ""
  done

  echo "=== LOG OZETLERI (ILK 20 + OLAYLAR + SON 120 SATIR) ==="
  while IFS=$'\t' read -r t_name d_name rc elapsed lines bytes log_file; do
    [[ "$t_name" == "test" ]] && continue
    echo ""
    echo "### ${t_name}/${d_name}.log | rc=${rc} | ${elapsed}s | ${lines} satir | ${bytes} B"
    if [[ ! -s "$log_file" ]]; then
      echo "(BOS)"
    elif (( lines <= 160 )); then
      cat "$log_file"
    else
      echo "--- [ILK 20] ---"
      head -n 20 "$log_file"
      echo "--- [KILITLENME/KURTARMA (maks 10)] ---"
      grep -m 10 -iE "deadlock|kilitlen|kurban|kurtar|victim|recover|dl-monitor|dongu|döngü" "$log_file" || echo "(eslesme yok)"
      echo "--- [SON 120] ---"
      tail -n 120 "$log_file"
    fi
  done < "$META_TSV"
} > "$PACK_FILE"

echo "=========================================="
echo "Tamamlandi | Hata: ${fail_count}/${total_runs}"
echo "Ham loglar   : ${OUT_DIR}/test1..test${NUM_RUNS}/"
echo "Analiz paketi: ${PACK_FILE} ($(wc -l < "$PACK_FILE") satir, $(wc -c < "$PACK_FILE") B)"
echo "=========================================="
(( fail_count == 0 ))
