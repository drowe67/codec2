# Codec 2 README

Codec 2 is an open source (LGPL 2.1) low bit rate speech codec: https://github.com/drowe67/codec2 written in C99 standard C.

Also included:

  + The FreeDV raw data API for sending data over HF radio channels, using an OFDM modem and LDPC FEC [README_data](README_data.md). This is optional, see [HF Data Modes](#hf-data-modes).

## Status and Older Versions

Codec 2 is maintained, but is no longer under active development.

Version 2.0.0 contains the Codec 2 speech codec and the FreeDV HF data modes. By default only the speech codec is built; the HF data modes are a build option. [Release 1.3.0](https://github.com/drowe67/codec2/releases/tag/1.3.0) is the final release containing the legacy FreeDV voice modes (1600, 700C, 700D, 700E, 2020), the VHF modes (2400A, 2400B, 800XA), the FSK modem and FSK_LDPC data mode, and the SM1000 firmware.

## Pull Requests, Feature Requests

Before writing any code or submitting a PR - **please discuss** the PR by raising a GitHub Issue.

Some key guidelines about the code in the `codec2` repo:
1. Only code that is required to build, test, or document libcodec2 goes in codec2.
2. Experimental work, code used for algorithm development, should go into some other repo.
3. Only widely used “production” code goes in codec2. If it has an user base of < 2 (e.g. personal projects, early R&D) - it should be application code or a fork.

## Third Party Implementations

The Codec 2 reference implementation in this repository is licensed under the LGPL 2.1. Developers of third party implementations of Codec 2, including AI assisted implementations, are responsible for the licensing and legal status of their own work. No advice on, or endorsement of, any particular approach is given. Claims that a third party implementation is compatible with Codec 2 are also the responsibility of its developers. Verifying the interoperability of a speech codec is not straightforward, and no such claims have been reviewed or endorsed.

## Quickstart

1. Install packages (Debian/Ubuntu):
   ```
   sudo apt install git build-essential cmake
   ```
   Fedora/RH distros:
   ```
   sudo dnf groupinstall "Development Tools" "C Development Tools and Libraries"
   sudo dnf install cmake
   ```
   
1. Build Codec 2:
   ```
   git clone https://github.com/drowe67/codec2.git
   cd codec2
   mkdir build_linux
   cd build_linux
   cmake ..
   make
   ```

1. Listen to Codec 2:
   ```
   ./demo/c2demo ../raw/hts1a.raw hts1a_c2.raw
   aplay -f S16_LE ../raw/hts1a.raw
   aplay -f S16_LE hts1a_c2.raw
   ```
1. Compress, decompress and then play a file using Codec 2 at 2400 bit/s:
   ```
   ./src/c2enc 2400 ../raw/hts1a.raw hts1a_c2.bit
   ./src/c2dec 2400 hts1a_c2.bit hts1a_c2_2400.raw 
   ```
   which can be played with:
   ```
   aplay -f S16_LE hts1a_c2_2400.raw
   ```
   Or using Codec 2 using 700C (700 bits/s):
   ```
   ./src/c2enc 700C ../raw/hts1a.raw hts1a_c2.bit
   ./src/c2dec 700C hts1a_c2.bit hts1a_c2_700.raw
   aplay -f S16_LE hts1a_c2_700.raw
   ```
1. If you prefer a one-liner without saving to files:
   ```
   ./src/c2enc 1300 ../raw/hts1a.raw - | ./src/c2dec 1300 - - | aplay -f S16_LE
   ```

1. Or you can use your microphone and headphones to encode and listen to the result on the fly:
   ```
   br=1300; arecord -f S16_LE -c 1 -r 8000 | ./src/c2enc $br - - | ./src/c2dec $br - - | aplay -f S16_LE -
   ```
   
## Documentation

An algorithm description can be found in `doc/codec2.pdf`. The algorithm description is licensed under the Creative Commons Attribution 4.0 International License (CC BY 4.0); the source code is licensed under the LGPL 2.1.

## Programs

+ See `demo` directory for simple examples of using Codec 2 and the FreeDV raw data API.

+ `c2demo` encodes a file of speech samples, then decodes them and saves the result.

+ `c2enc` encodes a file of speech samples to a compressed file of encoded bits.  `c2dec` decodes a compressed file of bits to a file of speech samples.

+ `c2sim` is a simulation/development version of Codec 2.  It allows selective use of the various Codec 2 algorithms.  For example switching phase modelling or quantisation on and off.

The following are built with the HF data modes (`-DHF_DATA=ON`):

+ `freedv_data_raw_tx` & `freedv_data_raw_rx` are command line programs for the FreeDV raw data API (README_data).

+ `ldpc_*` are LDPC encoder/decoder command line programs, based on the CML library.

+ `ofdm_*` are OFDM PSK HF modem command line programs (README_ofdm).

+ `ch` is an HF channel simulator.

## HF Data Modes

The HF data modes (the OFDM modem, LDPC FEC and the FreeDV raw data API) are optional. To build them:
```
cmake -DHF_DATA=ON ..
make
```
This adds the HF data modes to `libcodec2`, installs the `freedv_api.h`, `codec2_ofdm.h` and `codec2_modem_stats.h` headers, and builds the HF data command line programs and demos. Applications using the FreeDV raw data API need a `libcodec2` built with this option.

## Building and Running Unit Tests

CTest is used as a test framework. The HF data mode tests also use [GNU Octave](https://www.gnu.org/software/octave/) scripts.

1. Install the packages needed by the Codec 2 tests on Ubuntu with:
   ```
   sudo apt install python3 pkg-config clang-format texlive-latex-extra texlive-science texlive-font-utils
   ```
1. To build and run the tests:
   ```
   cd ~/codec2
   rm -Rf build_linux && mkdir build_linux
   cd build_linux
   cmake -DUNITTEST=1 ..
   make
   ctest
   ```

1. To also build and test the HF data modes, install GNU Octave and some more packages:
   ```
   sudo apt install octave octave-common octave-signal octave-dev gnuplot python3-numpy sox valgrind p7zip-full
   ```
   and configure with:
   ```
   cmake -DUNITTEST=1 -DHF_DATA=ON ..
   ```

1. To just run tests without rebuilding:
   ```
   ctest
   ```

1. To get a verbose run (e.g. for test debugging):
   ```
   ctest -V
   ```

1. To just run a single test:
   ```
   ctest -R test_synthesis
   ```

1. To list the available tests:
   ```
   ctest -N
   ```

1. With `-DHF_DATA=ON`, many Octave scripts rely on the CML LDPC library.  To run these from the Octave CLI, you need to set
   the `CML_PATH` environment variable.  A convenient way to do this is using a `.octaverc` file
   in your `codec/octave` directory.  For example on a Linux machine, create a `.octaverc` file:
   ```
   setenv("CML_PATH","../build_linux/cml")
   ```  
   
## Testing Codec 2

The ctests include unit tests for the Codec 2 DSP. Each uses contrived or real signals with a known right answer, prints its measurements, and has a pass/fail threshold based on the measured performance of this implementation. The tests were checked by deliberately injecting faults typical of a port (for example to fixed point or another language) and confirming the test fails.

Developers of 3rd party implementations may find these tests useful. They are not a certification: how an implementation is tested, and what is claimed about it, is up to its developers (see [Third Party Implementations](#third-party-implementations)).

| Test | Source | What it checks | Faults it catches |
| --- | --- | --- | --- |
| test_lsp_round_trip | [unittest/tlsp.c](unittest/tlsp.c) | LPC to LSP to LPC without quantisation, on speech and on contrived filters (poles near the unit circle, close together, near 0 and Fs/2): all roots found, LSPs ordered, stable filters, spectral distortion | Lost roots (coarse root search, reduced precision LPCs), out of order LSPs, unstable filters |
| test_synthesis | [unittest/tsynth.c](unittest/tsynth.c) | Contrived models through the sinusoidal synthesiser over many frames: SNR against ideal sinusoids (overall and worst frame), gain and phase of each harmonic | Overlap-add off-by-one, synthesis window ramps, IFFT scaling, phase sign, time reference, harmonic to FFT bin rounding, reduced precision IFFT |
| test_analysis | [unittest/tanalysis.c](unittest/tanalysis.c) | A contrived harmonic signal (known pitch, amplitudes and phases, several pitches) through the analysis window, DFT, pitch refinement and amplitude/phase estimation; a contrived flat spectrum to check the harmonic bands tile the spectrum | Analysis window off centre or not normalised, phase sign, pitch refinement step and search range, harmonic bin rounding, amplitude band edges, amplitude scaling, reduced precision (8 bits) windowed input |
| test_nlp | [unittest/tnlp.c](unittest/tnlp.c) | Contrived harmonic signals with known pitch through the NLP pitch estimator: pitch sweeps from 80 to 400 Hz with a speech like spectrum, a missing fundamental, and octave traps (strong 2nd harmonic, strong even harmonics); rising and falling pitch glides. The pitch period must be within 4 samples, so pitch refinement can recover it | Octave and sub-multiple errors (post processing removed, threshold or search interval changed), DC notch filter, decimation filter, bin to frequency scaling |
| test_quantisers | [unittest/tquant.c](unittest/tquant.c) | Decode/encode round trips of every quantiser: scalar (Wo, energy, LSPs), differential LSPs (closed loop predictor, inputs off the quantiser grid), joint Wo/energy VQ (predictor state), multi stage LSP and 700C VQs (recovery of exact codevector combinations, decoders), bit packing (bit order, Gray code). `tquant 3200` runs just the checks for one mode | Index rounding, step size, log/linear mix ups, energy scaling, open loop predictor, decoder accumulation, predictor state and coefficients, VQ decoder stride and index order, reduced m-best search, Gray decoding, bit order |
| test_codec2_end_to_end | [unittest/tcodec2.c](unittest/tcodec2.c) | Codec 2 3200 end to end, using only `codec2_encode()` and `codec2_decode()`: contrived vowels (all pole formant filters, F0 80 to 380 Hz, three levels), shaped noise and silence. The decoded speech is checked for F0, voicing (periodicity), spectral envelope against the expected post filtered envelope, level and the first harmonic, per case and averaged over all cases | Post filter or bass boost missing, log/linear energy errors, energy index offset, Wo step and rounding, Gray decoding, LSP differences not accumulated, LPC analysis window missing, voicing inverted, sub frame order, first harmonic correction, background noise estimate |
| test_codec2_instances | [unittest/tinstances.c](unittest/tinstances.c) | Codec 2 instances are independent, so the codec can be used from more than one thread: speech encoded and decoded by one instance (3200 and 700C) must be bit exact whether or not a second instance is encoding and decoding a different signal, interleaved frame by frame | Shared state between instances, e.g. a static random number generator in the phase synthesis or background noise declicker |

To run them:
```
cd build_linux
ctest -R "test_lsp_round_trip|test_synthesis|test_analysis|test_nlp|test_quantisers|test_codec2_end_to_end|test_codec2_instances" -V
```
`tsynth` can also write its output and error signals as audio files, as problems at the frame rate are easy to hear (see the comments in [unittest/tsynth.c](unittest/tsynth.c)).

## Directories
```
cmake       - cmake support files
demo        - Simple Codec 2 and FreeDV raw data API demo applications
doc         - documentation
octave      - Octave scripts used to support ctests
src         - C source code for Codec 2, OFDM modem, FreeDV raw data API
raw         - speech files in raw format (16 bits signed linear 8 kHz)
unittest    - Code to perform and support testing. Part of Debug build.
wav         - speech files in wave file format
```
## Debug Builds

1. To compile with debug symbols for using gdb:
   ```
   cd ~/codec2
   rm -Rf build_linux && mkdir build_linux
   cd build_linux
   CFLAGS=-g cmake ..
   make
   ```

## Building for Windows

We develop and test on Linux to the C99 standard. We recommend using MinGW to cross compile for Windows.

On Ubuntu Linux:
   ```
   sudo apt-get install mingw-w64
   mkdir build_windows && cd build_windows
   cmake .. -DCMAKE_SYSTEM_NAME=Windows -DCMAKE_C_COMPILER=x86_64-w64-mingw32-gcc -DUNITTEST=FALSE
   make
   ```

This will create a `libcodec2.dll` file for use with other applications.  Please note the command line programs (e.g. `c2enc.exe`) may not work exactly the same on the Windows CLI compared to running on a Unix machine/shell.  For example pipes may not function as expected, and ctests are not supported.

## Including Codec 2 in an Android project

In an Android Studio 'NDK' project (a project that uses 'native' code)
Codec 2 can be added to the project in the following way.

1. Add the Codec 2 source tree to your app (e.g. in app/src/main/codec2)
   (e.g. as a git sub-module).

1. Add Codec 2 to the CMakeList.txt (app/src/main/cpp/CMakeLists.txt):

    ```
    # Sets lib_src_DIR to the path of the target CMake project.
    set( codec2_src_DIR ../codec2/ )
    # Sets lib_build_DIR to the path of the desired output directory.
    set( codec2_build_DIR ../codec2/ )
    file(MAKE_DIRECTORY ${codec2_build_DIR})

    add_subdirectory( ${codec2_src_DIR} ${codec2_build_DIR} )

    include_directories(
	    ${codec2_src_DIR}/src
	    ${CMAKE_CURRENT_BINARY_DIR}/../codec2
    )
    ```
     
1. Add Codec 2 to the target_link_libraries in the same file.

## Building Codec 2 for Microcontrollers

Codec 2 requires a hardware Floating Point Unit (FPU) to run in real time.

Two build options have been added to support building on microcontrollers:
1. Setting the `cmake` variable MICROCONTROLLER_BUILD disables position independent code (-fPIC is not used).  This was required for the IMRT1052 used in Teensy 4/4.1).

1. On ARM machines, setting the C Flag \_\_EMBEDDED\_\_ and linking with the ARM CMSIS library will improve performance on ARM-based microcontrollers. \_\_REAL\_\_ and FDV\_ARM\_MATH are additional ARM-specific options that can be set to improve performance if required, especially with OFDM modes.

A CMakeLists.txt example for a microcontroller is below:

```
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)
set(MICROCONTROLLER_BUILD 1)

set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -mlittle-endian -ffunction-sections -fdata-sections -g -O3")
set(CMAKE_EXE_LINKER_FLAGS "${CMAKE_EXE_LINKER_FLAGS} -ffunction-sections -fdata-sections")

add_definitions(-DCORTEX_M7 -D__EMBEDDED__)
add_definitions(-DFREEDV_MODE_EN_DEFAULT=0 -DFREEDV_MODE_DATAC1_EN=1 -DFREEDV_MODE_DATAC3_EN=1 -DCODEC2_MODE_EN_DEFAULT=0 -DCODEC2_MODE_3200_EN=1)
set(HF_DATA ON) # only needed for the HF data modes
                    
FetchContent_Declare(codec2
    GIT_REPOSITORY https://github.com/drowe67/codec2.git
    GIT_TAG origin/main
    GIT_SHALLOW ON
    GIT_PROGRESS ON
)
FetchContent_GetProperties(codec2)
if(NOT ${codec2_POPULATED})
    FetchContent_Populate(codec2)
endif()
set(CMAKE_REQUIRED_FLAGS "")

add_subdirectory(${codec2_SOURCE_DIR} ${codec2_BINARY_DIR} EXCLUDE_FROM_ALL)
```

## Building Debian packages

To build Debian packages, simply run the "cpack" command after running "make". This will generate the following packages:

+ codec2: Contains the .so and .a files for linking/executing applications dependent on Codec2.
* codec2-dev: Contains the header files for development using Codec2.

Once generated, they can be installed with "dpkg -i".
