#!/bin/sh
# codebook_tables.sh
#
# Generates the quantiser table appendix of codec2.tex from the codebook
# files in src/codebook, so the document always matches the source.
# Small tables are typeset; the large 700C VQ tables are embedded in the
# PDF as file attachments.
#
# usage: ./codebook_tables.sh path/to/src/codebook > codebook_tables.tex

CB=$1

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

printf '%s\n' '\subsection{Codec 2 3200}'
printf '\n'
printf '%s\n' 'Codec 2 3200 quantises the LSP frequency differences with the scalar quantisers in \texttt{dlsp1.txt} to \texttt{dlsp10.txt} (\texttt{encode\_lspds\_scalar()} in \emph{quantise.c}). Each file has 32 levels in Hz. Pitch and energy use scalar quantisers defined in the source code.'
printf '\n'
for i in 1 2 3 4 5 6 7 8 9 10; do
  table "$CB/dlsp$i.txt" "dlsp$i.txt"
done

printf '%s\n' '\subsection{Codec 2 700C}'
printf '\n'
printf '%s\n' 'Codec 2 700C quantises the frame energy with the scalar quantiser in \texttt{newamp1\_energy\_q.txt} (dB):'
printf '\n'
table "$CB/newamp1_energy_q.txt" "newamp1_energy_q.txt"
printf 'The rate $K=20$ spectral magnitude vectors are quantised with a two stage vector quantiser, \\texttt{train\\_120\\_1.txt} and \\texttt{train\\_120\\_2.txt}, each containing $m=512$ vectors of $k=20$ values. These tables are too large to typeset, and are embedded in this PDF as file attachments\\embedfile[filespec=train\\string_120\\string_1.txt]{\\detokenize{%s/train_120_1.txt}}\\embedfile[filespec=train\\string_120\\string_2.txt]{\\detokenize{%s/train_120_2.txt}}. The file format is a header line containing $k$ and $m$, followed by $m$ lines of $k$ values.\n' "$CB" "$CB"
