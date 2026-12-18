# README_ofdm

An Orthogonal Frequency Division Multiplexed (OFDM) modem using pilot assisted coherent QPSK and LDPC FEC, designed for HF SSB radio channels. It is used by the FreeDV raw data modes (DATAC0, DATAC1, DATAC3, DATAC4, DATAC13, DATAC14 and DATA_CUSTOM), see [README_data](README_data.md) for the modes and the raw data API.

The modem was originally developed for the FreeDV 700D digital voice mode. It was first implemented in GNU Octave, then ported to C. Automated unit tests check the Octave and C versions work together.

## Credits

Steve, David, Don, Richard

## References

1. Spreadsheet describing the [waveform design](doc/modem_codec_frame_design.ods).

1. [README_data](README_data.md) describes the raw data modes and API built on this modem.

# Examples

Built as part of codec2 with the HF data modes (`cmake -DHF_DATA=ON ..`), see [README](README.md#hf-data-modes). `ofdm_mod` and `ofdm_demod` default to DATAC0, use `--mode` to select another mode. Run these from the `build_linux` directory.

1. Modulate and demodulate 10 seconds of uncoded test frames, and count errors:
   ```
   ./src/ofdm_mod --mode datac0 --in /dev/zero --testframes 10 | ./src/ofdm_demod --mode datac0 --out /dev/null --testframes --verbose 1
   ```

1. The same with LDPC FEC:
   ```
   ./src/ofdm_mod --mode datac0 --in /dev/zero --ldpc --testframes 10 | ./src/ofdm_demod --mode datac0 --out /dev/null --ldpc --testframes --verbose 1
   ```

1. DATAC0 through an AWGN channel at about 0 dB SNR, using the `ch` channel simulator:
   ```
   ./src/ofdm_mod --mode datac0 --in /dev/zero --ldpc --testframes 60 --txbpf | ./src/ch - - --No -14 -f -50 | ./src/ofdm_demod --mode datac0 --out /dev/null --testframes --ldpc --verbose 1
   <snip>
   ch: SNR3k(dB):     0.05  C/No....:    34.82
   BER......: 0.0301 Tbits: 34560 Terrs:  1040 Tpackets:   135 SNR3kdB: -0.94
   Coded BER: 0.0000 Tbits: 17280 Terrs:     0
   Coded PER: 0.0000 Tpkts:   135 Tpers:     0 Thruput:   135
   ```

1. DATAC0 through a Multipath Poor (MPP) HF channel at about 4 dB SNR:
   ```
   ./src/ofdm_mod --mode datac0 --in /dev/zero --ldpc --testframes 60 --txbpf | ./src/ch - - --No -18 -f -10 --mpp --fading_dir unittest | ./src/ofdm_demod --mode datac0 --out /dev/null --testframes --ldpc --verbose 1
   <snip>
   ch: SNR3k(dB):     4.05  C/No....:    38.82
   BER......: 0.0531 Tbits: 34560 Terrs:  1836 Tpackets:   135 SNR3kdB:  1.66
   Coded BER: 0.0106 Tbits: 17280 Terrs:   184
   Coded PER: 0.0667 Tpkts:   135 Tpers:     9 Thruput:   126
   ```
   The fading files in `unittest` are generated when building with `-DUNITTEST=1 -DHF_DATA=ON`.

1. DATAC3 in a low SNR AWGN channel:
   ```
   ./src/ofdm_mod --mode datac3 --ldpc --in /dev/zero --testframes 60 | ./src/ch - - --No -11 | ./src/ofdm_demod --mode datac3 --ldpc --out /dev/null --testframes -v 1
   <snip>
   ch: SNR3k(dB):    -3.46  C/No....:    31.31
   BER......: 0.1013 Tbits: 32768 Terrs:  3318 Tpackets:    16 SNR3kdB: -2.87
   Coded BER: 0.0052 Tbits: 16384 Terrs:    85
   Coded PER: 0.0625 Tpkts:    16 Tpers:     1 Thruput:    15
   ```
   Note despite the raw BER of 10%, 15 of the 16 packets are received error free.

1. Log the C demodulator states, and plot them using Octave:
   ```
   ./src/ofdm_mod --mode datac0 --in /dev/zero --testframes 10 | ./src/ofdm_demod --mode datac0 --out /dev/null --testframes --log demod_dump.txt
   cd ../octave
   octave:1> ofdm_demod_c("../build_linux/demod_dump.txt", "datac0")
   ```

1. The Octave and C versions of the modem interoperate. The Octave LDPC scripts need the `CML_PATH` environment variable set, see [README](README.md). Octave transmitter, C receiver:
   ```
   octave:1> ofdm_ldpc_tx('ofdm_test.raw','datac0',1,100,'awgn','bursts',3)
   build_linux$ ./src/ofdm_demod --mode datac0 --in ../octave/ofdm_test.raw --out /dev/null --testframes --ldpc --verbose 1 --packetsperburst 1
   ```
   C transmitter, Octave receiver:
   ```
   build_linux$ ./src/ofdm_mod --mode datac1 --in /dev/zero --testframes 20 --ldpc > ../octave/ofdm_test.raw
   octave:1> ofdm_ldpc_rx('ofdm_test.raw','datac1')
   ```

# 700D Test Waveform

The 700D OFDM configuration (`--mode 700D`) is kept as a test waveform for the modem. It is used by the tests that compare the C and Octave versions of the modem frame by frame (`unittest/tofdm.c` and `octave/tofdm.m`). The FreeDV 700D voice mode is not part of this version of codec2, see the README for the last release that contains it.

# C Code

| File | Description |
| :-- | :-- |
| ofdm.c | OFDM library |
| codec2_ofdm.h | API header file for OFDM library |
| ofdm_mode.c | Configurations of the OFDM modes |
| ofdm_get_test_bits | Generate OFDM test frames |
| ofdm_mod | OFDM modulator command line program |
| ofdm_demod | OFDM demodulator command line program, supports uncoded (raw) and LDPC coded test frames, and can output LLRs to an external LDPC decoder |
| ofdm_put_test_bits | Measure BER in OFDM test frames |
| unittest/tofdm | Run C port of modem to compare with Octave version (see octave/tofdm) |
| unittest/tofdm_acq | Run C burst acquisition to compare with Octave version (see octave/tofdm_acq) |
| ch | C channel simulator |

# Octave Scripts

| File | Description |
| :-- | :-- |
| ofdm_lib | OFDM library |
| ofdm_mode | Configurations of the OFDM modes |
| ofdm_tx | Modulate test frames to a file of samples, can add channel impairments |
| ofdm_rx | Demod from a sample file and count errors |
| ofdm_ldpc_tx | OFDM modulator with LDPC FEC |
| ofdm_ldpc_rx | OFDM demodulator with LDPC FEC |
| ofdm_demod_c | Plot states logged by the C demodulator |
| tofdm | Compares Octave and C ports of modem |
