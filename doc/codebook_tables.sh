#!/bin/sh
# codebook_tables.sh
#
# Generates the quantiser tables for the "Quantisation and Bit Packing"
# appendix of codec2.tex from the codebook files in src/codebook, so the
# document always matches the source. Small tables are typeset; the
# large 700C VQ tables are embedded in the PDF as file attachments.
#
# usage: ./codebook_tables.sh path/to/src/codebook 3200|700c > codebook_mode.tex

CB=$1
MODE=$2

# typeset one codebook file (header "k m", then m vectors of k values)
table() {
  awk -v name="$2" 'BEGIN { gsub(/_/, "\\_", name) }
    NR==1 { k=$1; m=$2; next }
    { for (i=1; i<=NF; i++) v[n++]=$i }
    END {
      printf "\\noindent\\texttt{%s} ($k=%d$, $m=%d$):\\\\\n{\\small ", name, k, m
      for (i=0; i<n; i++) printf "%g%s", v[i], (i<n-1) ? ", " : ""
      printf "}\n\n\\medskip\n"
    }' "$1"
}

case $MODE in
  3200)
    for i in 1 2 3 4 5 6 7 8 9 10; do
      table "$CB/dlsp$i.txt" "dlsp$i.txt"
    done
    ;;
  700c)
    table "$CB/newamp1_energy_q.txt" "newamp1_energy_q.txt"
    printf '\\embedfile[filespec=train\\string_120\\string_1.txt]{\\detokenize{%s/train_120_1.txt}}\\embedfile[filespec=train\\string_120\\string_2.txt]{\\detokenize{%s/train_120_2.txt}}%%\n' "$CB" "$CB"
    ;;
  *)
    echo "usage: $0 path/to/src/codebook 3200|700c" >&2
    exit 1
    ;;
esac
