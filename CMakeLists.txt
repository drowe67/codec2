#
# Codec2 - Next-Generation Digital Voice for Two-Way Radio
#
# CMake configuration contributed by Richard Shaw (KF5OIM)
# Please report questions, comments, problems, or patches to the freetel
# mailing list: https://lists.sourceforge.net/lists/listinfo/freetel-codec2
#

# Note: this has to be at the beginning of the file in order for CMake to 
# actually recognize this override (vs. simply telling the macOS build toolchain
# to mandate the current release).
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.9" CACHE STRING "Minimum OS X deployment version")

cmake_minimum_required(VERSION 3.13)
project(CODEC2
  VERSION 1.3.0
  DESCRIPTION "Next-Generation Digital Voice for Two-Way Radio"
  HOMEPAGE_URL "https://github.com/drowe67/codec2"
  LANGUAGES C
  )

include(GNUInstallDirs)
mark_as_advanced(CLEAR
    CMAKE_INSTALL_BINDIR
    CMAKE_INSTALL_INCLUDEDIR
    CMAKE_INSTALL_LIBDIR
)

#
# Prevent in-source builds
# If an in-source build is attempted, you will still need to clean up a few
# files manually.
#
set(CMAKE_DISABLE_SOURCE_CHANGES ON)
set(CMAKE_DISABLE_IN_SOURCE_BUILD ON)
if("${CMAKE_SOURCE_DIR}" STREQUAL "${CMAKE_BINARY_DIR}")
  message(FATAL_ERROR "In-source builds in ${CMAKE_BINARY_DIR} are not "
   "allowed, please remove ./CMakeCache.txt and ./CMakeFiles/, create a "
   "separate build directory and run cmake from there.")
endif("${CMAKE_SOURCE_DIR}" STREQUAL "${CMAKE_BINARY_DIR}")

# Set default build type
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE "Debug")
endif()

# Build universal ARM64 and x86_64 binaries on Mac.
if(BUILD_OSX_UNIVERSAL)
set(CMAKE_OSX_ARCHITECTURES "x86_64;arm64")
endif(BUILD_OSX_UNIVERSAL)
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.9" CACHE STRING "Minimum OS X deployment version")

#
# Find the git hash if this is a working copy.
#
if(EXISTS ${CMAKE_SOURCE_DIR}/.git)
    find_package(Git)
    if(Git_FOUND)
        execute_process(
            COMMAND "${GIT_EXECUTABLE}" rev-parse --short HEAD
            WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
            RESULT_VARIABLE res
            OUTPUT_VARIABLE CODEC2_HASH
            ERROR_QUIET
            OUTPUT_STRIP_TRAILING_WHITESPACE)
        message(STATUS "Codec2 current git hash: ${CODEC2_HASH}")
        add_definitions(-DGIT_HASH="${CODEC2_HASH}")
    else()
        message(WARNING "Git not found. Can not determine current commit hash.")
        add_definitions(-DGIT_HASH="Unknown")
    endif()
else()
        add_definitions(-DGIT_HASH="None")
endif()

set(ARCHIVE_NAME "codec2-${CODEC2_VERSION_MAJOR}.${CODEC2_VERSION_MINOR}.${CODEC2_VERSION_PATCH}")
add_custom_target(dist
    COMMAND git archive --prefix=${ARCHIVE_NAME}/ HEAD
        | bzip2 > ${CMAKE_BINARY_DIR}/${ARCHIVE_NAME}.tar.bz2
    WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})

# Set default C flags.
set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -Wall -Wno-strict-overflow")

# Check for what C standard is supported.
if(NOT WIN32)
include(CheckCCompilerFlag)
CHECK_C_COMPILER_FLAG("-std=gnu11" COMPILER_SUPPORTS_GNU11)
CHECK_C_COMPILER_FLAG("-std=gnu99" COMPILER_SUPPORTS_GNU99)

if(COMPILER_SUPPORTS_GNU11)
    set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -std=gnu11")
elseif(COMPILER_SUPPORTS_GNU99)
   set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -std=gnu99")
else()
   message(SEND_ERROR "Compiler doesn't seem to support at least gnu99, might cause problems" )
endif()
endif(NOT WIN32)

# -fPIC is implied on MinGW...
if((NOT WIN32) AND (NOT MICROCONTROLLER_BUILD))
    set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -fPIC")
endif()

set(CMAKE_C_FLAGS_DEBUG "-g -O2 -DDUMP")
set(CMAKE_C_FLAGS_RELEASE "-O3")

#
# Setup Windows/MinGW specifics here.
#
if(MINGW)
    message(STATUS "System is MinGW.")
endif(MINGW)

#
# Default options
#
option(BUILD_SHARED_LIBS
    "Build shared library. Set to OFF for static library." ON)
option(UNITTEST "Build unittest binaries." OFF)

include(CheckIncludeFiles)
check_include_files("stdlib.h" HAVE_STDLIB_H)
check_include_files("string.h" HAVE_STRING_H)

include(CheckSymbolExists)
# Check if _GNU_SOURCE is available.
if (NOT DEFINED _GNU_SOURCE)
  check_symbol_exists(__GNU_LIBRARY__ "features.h" _GNU_SOURCE)

  if (NOT _GNU_SOURCE)
    unset(_GNU_SOURCE CACHE)
    check_symbol_exists(_GNU_SOURCE "features.h" _GNU_SOURCE)
  endif()
endif()

if (_GNU_SOURCE)
    add_definitions(-D_GNU_SOURCE=1)
endif()

check_symbol_exists(floor  math.h   HAVE_FLOOR)
check_symbol_exists(ceil   math.h   HAVE_CEIL)
check_symbol_exists(pow    math.h   HAVE_POW)
check_symbol_exists(sqrt   math.h   HAVE_SQRT)
check_symbol_exists(sin    math.h   HAVE_SIN)
check_symbol_exists(cos    math.h   HAVE_COS)
check_symbol_exists(atan2  math.h   HAVE_ATAN2)
check_symbol_exists(log10  math.h   HAVE_LOG10)
check_symbol_exists(round  math.h   HAVE_ROUND)
check_symbol_exists(getopt getopt.h HAVE_GETOPT)

configure_file ("${PROJECT_SOURCE_DIR}/cmake/config.h.in"
                "${PROJECT_BINARY_DIR}/config.h" )
# Output path is such that #include <codec2/version.h> in codec2.h works
set(CODEC2_VERSION_PATH "${PROJECT_BINARY_DIR}/codec2")
configure_file ("${PROJECT_SOURCE_DIR}/cmake/version.h.in"
                "${CODEC2_VERSION_PATH}/version.h" )
include_directories(${PROJECT_BINARY_DIR})

# CMake Package setup
#include(CMakePackageConfigHelpers)
#configure_package_config_file(cmake/codec2-config.cmake.in
#    ${CMAKE_CURRENT_BINARY_DIR}/codec2-config.cmake
#    INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/codec2
#    PATH_VARS CMAKE_INSTALL_INCLUDEDIR
#)

#

#
# codec2 library and demo apps
#
add_subdirectory(src)
add_subdirectory(demo)

if(UNITTEST)
    # Pthread Library
    find_package(Threads REQUIRED)
    message(STATUS "Threads library flags: ${CMAKE_THREAD_LIBS_INIT}")

    add_subdirectory(unittest)
endif(UNITTEST)

message(STATUS "Build type is: " ${CMAKE_BUILD_TYPE})
string(TOUPPER ${CMAKE_BUILD_TYPE} _FLAGS)
if(_FLAGS STREQUAL "NONE")
    message(STATUS "Compiler Flags: " ${CMAKE_C_FLAGS})
else()
    message(STATUS "Compiler Flags: " ${CMAKE_C_FLAGS} ${CMAKE_C_FLAGS_${_FLAGS}})
endif()
message(STATUS "Libraries linked: " ${CMAKE_REQUIRED_LIBRARIES})

set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Next-Generation Digital Voice for Two-Way Radio")
set(CPACK_PACKAGE_VENDOR "CMake")
set(CPACK_PACKAGE_DESCRIPTION_FILE "${CMAKE_CURRENT_SOURCE_DIR}/README.md")
set(CPACK_RESOURCE_FILE_LICENSE "${CMAKE_CURRENT_SOURCE_DIR}/COPYING")
set(CPACK_PACKAGE_VERSION_MAJOR ${CODEC2_VERSION_MAJOR})
set(CPACK_PACKAGE_VERSION_MINOR ${CODEC2_VERSION_MINOR})
if(CODEC2_VERSION_PATCH)
    set(CPACK_PACKAGE_VERSION_PATCH ${CODEC2_VERSION_PATCH})
else()
    set(CPACK_PACKAGE_VERSION_PATCH 0)
endif()

# Return the date (yyyy-mm-dd)
string(TIMESTAMP DATE_RESULT "%Y-%m-%d" UTC)
message(STATUS "Compilation date = XX${DATE_RESULT}XX")

set(CPACK_PACKAGE_VERSION_PATCH "${CPACK_PACKAGE_VERSION_PATCH}-${DATE_RESULT}-${CODEC2_HASH}")

if(WIN32)
    #
    # Cpack NSIS installer configuration for Windows.
    # See: http://nsis.sourceforge.net/Download
    #

    # Detect if we're doing a 32-bit or 64-bit windows build.
    if(${CMAKE_SIZEOF_VOID_P} EQUAL 8)
        set(CMAKE_CL_64 TRUE)
    endif()
    configure_file(cmake/GetDependencies.cmake.in cmake/GetDependencies.cmake
        @ONLY
    )
    install(SCRIPT ${CMAKE_BINARY_DIR}/cmake/GetDependencies.cmake)
    set(CPACK_PACKAGE_INSTALL_DIRECTORY "Codec2")
    set(CPACK_CREATE_DESKTOP_LINKS "")
    set(CPACK_NSIS_DISPLAY_NAME "${CPACK_PACKAGE_INSTALL_DIRECTORY}")
    set(CPACK_NSIS_URL_INFO_ABOUT "https://github.com/drowe67/codec2")
    set(CPACK_NSIS_MODIFY_PATH ON)
    include(CPack)
elseif(UNIX AND NOT APPLE)
    # Linux packaging
    SET(CPACK_GENERATOR "DEB")
    SET(CPACK_DEBIAN_PACKAGE_MAINTAINER "Mooneer Salem <mooneer@gmail.com>") #required
    SET(CPACK_DEB_COMPONENT_INSTALL ON)
    SET(CPACK_DEBIAN_FILE_NAME DEB-DEFAULT)
    SET(CPACK_DEBIAN_ENABLE_COMPONENT_DEPENDS ON)
    SET(CPACK_DEBIAN_LIB_PACKAGE_NAME "codec2")
    include(CPack)
    cpack_add_component(lib REQUIRED)
    cpack_add_component(dev DEPENDS lib)
endif(WIN32)

########################################################################
# Create Pkg Config File
########################################################################
configure_file(
    ${CMAKE_CURRENT_SOURCE_DIR}/codec2.pc.in
    ${CMAKE_CURRENT_BINARY_DIR}/codec2.pc
    @ONLY
)

install(
    FILES ${CMAKE_CURRENT_BINARY_DIR}/codec2.pc
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/pkgconfig
    COMPONENT "codec2_devel"
)

##################################################################
# Tests
##################################################################

if(UNITTEST)
    include(CTest)
    enable_testing()

    add_test(NAME test_clang_format
             COMMAND sh -c "cd ${CMAKE_CURRENT_SOURCE_DIR};
                            clang-format --dry-run --Werror src/*.c src/*.h unittest/*.c demo/*.c")

    add_test(NAME test_codec2_doc
             COMMAND sh -c "cd ${CMAKE_CURRENT_SOURCE_DIR}/doc;
                             make clean;
                             CODEC2_SRC=${CMAKE_CURRENT_SOURCE_DIR} CODEC2_BINARY=${CMAKE_CURRENT_BINARY_DIR} JOBNAME=test make")

    add_test(NAME test_freedv_get_hash
             COMMAND sh -c "${CMAKE_CURRENT_BINARY_DIR}/unittest/thash")

if(UNIX) # Uses pthreads
     add_test(NAME test_fifo
             COMMAND $<TARGET_FILE:tfifo>
             )
endif()

    # 16<->8 kHz float resamplers

    # 16<->8 kHz short (int16) resamplers

    # 48<->8 kHz float resamplers

    # 48<->8 kHz short resamplers

    # Basic sanity check of Quisk complex band pass filter.  Note complex filtering cosw(wn) gives
    # just the +ve freq exp(jwn) so output power is 0.5 input power
    add_test(NAME test_quisk_filter
             COMMAND sh -c "cd ${CMAKE_CURRENT_SOURCE_DIR}/octave;
                            ${CMAKE_CURRENT_BINARY_DIR}/unittest/mksine in.raw 1500 1;
                            cat in.raw | ${CMAKE_CURRENT_BINARY_DIR}/unittest/tquisk_filter |
                            sox -t .s16 -r 8000 -c 1 - -t .s16 out.raw vol 2;
                            cd ${CMAKE_CURRENT_SOURCE_DIR}/octave;
                            DISPLAY=\"\" echo \"diff_fft_mag('in.raw','out.raw'); quit;\" | octave-cli -qf
                            ")
             set_tests_properties(test_quisk_filter PROPERTIES PASS_REGULAR_EXPRESSION "PASS")

    add_test(NAME test_CML_ldpcut
             COMMAND sh -c "cd ${CMAKE_CURRENT_SOURCE_DIR}/octave; CTEST_SINGLE=1 octave-cli -qf ldpcut.m")
             set_tests_properties(test_CML_ldpcut PROPERTIES PASS_REGULAR_EXPRESSION "Nerr: 0")

    add_test(NAME test_CML_ldpcut_one_stuffing
             COMMAND sh -c "cd ${CMAKE_CURRENT_SOURCE_DIR}/octave; CTEST_ONE_STUFFING=1 octave-cli -qf ldpcut.m")
             set_tests_properties(test_CML_ldpcut_one_stuffing PROPERTIES PASS_REGULAR_EXPRESSION "Ferrs: 0")

    # Golay (23,11) unit tests

    # check channel simulator measures correct Peak to Average Power Ratio (about 0dB) with a sine wave input signal
    add_test(NAME test_ch_papr
             COMMAND sh -c "cd ${CMAKE_CURRENT_BINARY_DIR};
                            ./unittest/mksine - 1000 10 | ./src/ch - /dev/null --ctest")

    add_test(NAME test_codec2_700c_octave_port
             COMMAND sh -c "
               cd ${CMAKE_CURRENT_BINARY_DIR}/src;
               ./c2sim ${CMAKE_CURRENT_SOURCE_DIR}/raw/hts1a.raw --phase0 --postfilter --dump hts1a --lpc 10 --dump_pitch_e hts1a_pitche.txt;
               cd ${CMAKE_CURRENT_BINARY_DIR}/unittest; ./tnewamp1 ${CMAKE_CURRENT_SOURCE_DIR}/raw/hts1a.raw;
               cd ${CMAKE_CURRENT_SOURCE_DIR}/octave;
               DISPLAY=\"\" octave-cli -qf --eval 'tnewamp1(\"${CMAKE_CURRENT_BINARY_DIR}/src/hts1a\", \"${CMAKE_CURRENT_BINARY_DIR}/unittest\")'")
             set_tests_properties(test_codec2_700c_octave_port PROPERTIES PASS_REGULAR_EXPRESSION "fails: 0")

    # -------------------------------------------------------------------------
    #                                FDMDV Modem
    # -------------------------------------------------------------------------

    # -------------------------------------------------------------------------
    #                                COHPSK Modem
    # -------------------------------------------------------------------------

    # -------------------------------------------------------------------------
    #                                OFDM Modem
    # -------------------------------------------------------------------------

    add_test(NAME test_OFDM_qam16
             COMMAND sh -c "${CMAKE_CURRENT_BINARY_DIR}/unittest/tqam16")

    add_test(NAME test_OFDM_modem_octave_port
             COMMAND sh -c "PATH_TO_TOFDM=${CMAKE_CURRENT_BINARY_DIR}/unittest/tofdm DISPLAY=\"\" octave-cli --no-gui -qf ${CMAKE_CURRENT_SOURCE_DIR}/octave/tofdm.m"
             WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/octave)
             set_tests_properties(test_OFDM_modem_octave_port PROPERTIES PASS_REGULAR_EXPRESSION "fails: 0")

    add_test(NAME test_OFDM_modem_octave_port_Nc_31
             COMMAND sh -c "NC=31 PATH_TO_TOFDM=${CMAKE_CURRENT_BINARY_DIR}/unittest/tofdm DISPLAY=\"\" octave-cli --no-gui -qf ${CMAKE_CURRENT_SOURCE_DIR}/octave/tofdm.m"
             WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/octave)
             set_tests_properties(test_OFDM_modem_octave_port_Nc_31 PROPERTIES PASS_REGULAR_EXPRESSION "fails: 0")

    add_test(NAME test_OFDM_modem_octave_qam16_uncoded
             COMMAND sh -c "cd ${CMAKE_CURRENT_SOURCE_DIR}/octave;
                            echo \"ofdm_tx('test_qam16.raw','qam16c1',3,12,'awgn','bursts',3); ofdm_rx('test_qam16.raw','qam16c1', 'passber', 0.05, 'packetsperburst', 1); quit\" |
                            DISPLAY=\"\" octave-cli")
             set_tests_properties(test_OFDM_modem_octave_qam16_uncoded PROPERTIES PASS_REGULAR_EXPRESSION "Pass")

    add_test(NAME test_OFDM_modem_esno_est_octave
             COMMAND sh -c "cd ${CMAKE_CURRENT_SOURCE_DIR}/octave;
                            echo 'pkg load signal; esno_est; esno_est_tests_octave' |
                            PATH_TO_UNITEST=${CMAKE_CURRENT_BINARY_DIR}/unittest/ DISPLAY=\"\" octave-cli")
             set_tests_properties(test_OFDM_modem_esno_est_octave PROPERTIES PASS_REGULAR_EXPRESSION "AWGN Pass.*MPP Pass")

    add_test(NAME test_OFDM_modem_esno_est_c
             COMMAND sh -c "cd ${CMAKE_CURRENT_SOURCE_DIR}/octave;
                            echo 'pkg load signal; esno_est; esno_est_tests_c' |
                            PATH_TO_UNITEST=${CMAKE_CURRENT_BINARY_DIR}/unittest/ DISPLAY=\"\" octave-cli")
             set_tests_properties(test_OFDM_modem_esno_est_c PROPERTIES PASS_REGULAR_EXPRESSION "AWGN Pass.*MPP Pass")

    #  ---------------------------------- Data Mode burst acquisition tests ----------------------------------

    add_test(NAME test_OFDM_modem_octave_burst_acq
             COMMAND sh -c "cd ${CMAKE_CURRENT_SOURCE_DIR}/octave;
                            echo \"ctest=1; ofdm_acquisition; quit\" | DISPLAY=\"\" octave-cli")
             set_tests_properties(test_OFDM_modem_octave_burst_acq PROPERTIES PASS_REGULAR_EXPRESSION "P.acq. = 1.00")

    add_test(NAME test_OFDM_modem_octave_datac0_postamble
             COMMAND sh -c "cd ${CMAKE_CURRENT_SOURCE_DIR}/octave;
                            echo \"ofdm_tx('test_datac0.raw','datac0',1,100,'awgn','bursts',3); ofdm_rx('test_datac0.raw','datac0','packetsperburst',1,'postambletest','passber', 1E-6); quit\" |
                            DISPLAY=\"\" octave-cli")
             set_tests_properties(test_OFDM_modem_octave_datac0_postamble PROPERTIES PASS_REGULAR_EXPRESSION "Pass")

    # Check C port of burst acquisition
    add_test(NAME test_OFDM_modem_burst_acq_port
             COMMAND sh -c "cd ${CMAKE_CURRENT_SOURCE_DIR}/octave;
                            echo \"tofdm_acq; quit\" | PATH_TO_UNITTEST=${CMAKE_CURRENT_BINARY_DIR}/unittest DISPLAY=\"\" octave-cli")
             set_tests_properties(test_OFDM_modem_burst_acq_port PROPERTIES PASS_REGULAR_EXPRESSION "PASS")

    # Realised Doppler spread of the fading channel model matches the requested spread
    add_test(NAME test_doppler_spread
             COMMAND sh -c "cd ${CMAKE_CURRENT_SOURCE_DIR}/octave;
                            DISPLAY=\"\" octave-cli -qf --eval doppler_spread_test")
             set_tests_properties(test_doppler_spread PROPERTIES PASS_REGULAR_EXPRESSION "PASS")

    # Give uncoded Octave burst data modem a workout on a poor channel (0dB SNR MPP)
    add_test(NAME test_OFDM_modem_octave_datac0_mpp
             COMMAND sh -c "cd ${CMAKE_CURRENT_SOURCE_DIR}/octave;
                            echo \"ofdm_tx('test_datac0.raw','datac0',1,0,'mpp','bursts',10); \
                                   ofdm_rx('test_datac0.raw','datac0','packetsperburst',1,'passpacketcount',9);\
                                   quit\" |
                            DISPLAY=\"\" octave-cli")
             set_tests_properties(test_OFDM_modem_octave_datac0_mpp PROPERTIES PASS_REGULAR_EXPRESSION "Pass")

    # Same for coded Octave burst data modem - look out for bit rot as simulations evolve ....
    add_test(NAME test_OFDM_modem_octave_datac0_mpp_coded
             COMMAND sh -c "cd ${CMAKE_CURRENT_SOURCE_DIR}/octave;
                            echo \"ofdm_ldpc_tx('test_datac0.raw','datac0',1,0,'mpp','bursts',10); \
                                   ofdm_ldpc_rx('test_datac0.raw','datac0','packetsperburst',1,'passpacketcount',9);\
                                   quit\" |
                            DISPLAY=\"\" octave-cli")
             set_tests_properties(test_OFDM_modem_octave_datac0_mpp_coded PROPERTIES PASS_REGULAR_EXPRESSION "Pass")

    # Check Octave and C compressed waveforms are about the same
    add_test(NAME test_OFDM_modem_datac0_compression
             COMMAND sh -c "cd ${CMAKE_CURRENT_SOURCE_DIR}/unittest;
                            ./check_comp.sh ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_BINARY_DIR}/src")

    #  ---------------------------------- ofdm_mod/demod level C modem tests ----------------------------------

    # noise free uncoded test using the 700D test waveform, including reading and writing payload bits
    add_test(NAME test_OFDM_modem_700D
             COMMAND sh -c "cd ${CMAKE_CURRENT_BINARY_DIR}/src;
                            ./ofdm_get_test_bits - |
                            ./ofdm_mod --mode 700D |
                            ./ofdm_demod --mode 700D --testframes > /dev/null")

    # noise free coded test using the 700D test waveform, including reading and writing payload bits
    add_test(NAME test_OFDM_modem_700D_ldpc
             COMMAND sh -c "cd ${CMAKE_CURRENT_BINARY_DIR}/src;
                            ./ofdm_get_test_bits - --length 112 |
                            ./ofdm_mod --mode 700D --ldpc |
                            ./ofdm_demod --mode 700D --ldpc --testframes > /dev/null")

    # DATAC0 (default mode) at about 0 dB SNR, a few % raw BER
    add_test(NAME test_OFDM_modem_AWGN_BER
             COMMAND sh -c "cd ${CMAKE_CURRENT_BINARY_DIR}/src;
                            ./ofdm_mod --in /dev/zero --ldpc --testframes 60 --txbpf | 
                            ./ch - - --No -14 -f -50 | 
                            ./ofdm_demod --out /dev/null --testframes --ldpc --verbose 1"
             )

    add_test(NAME test_OFDM_modem_fading_BER
             COMMAND sh -c "cd ${CMAKE_CURRENT_SOURCE_DIR}/unittest;
                            PATH=$PATH:${CMAKE_CURRENT_BINARY_DIR}/src ./ofdm_fade.sh ${CMAKE_CURRENT_BINARY_DIR}/unittest")

    # -------------------------------------------------------------------------
    #                                OFDM Data modes
    # -------------------------------------------------------------------------

    # To integrate a new mode/waveform we prototype in Octave, get the core OFDM modem
    # running in C (ofdm_mod & ofdm_demod), then the FreeDV raw data API.
    # Here we test Octave and the C versions of the OFDM modem working together, to help
    # prevent any bit rot between them

    # DATAC0 burst mode Octave Tx, C Rx
    add_test(NAME test_OFDM_modem_datac0_octave_burst
             COMMAND sh -c "cd ${CMAKE_CURRENT_SOURCE_DIR}/octave;
                            DISPLAY=\"\" octave-cli -qf --eval \"ofdm_ldpc_tx('${CMAKE_CURRENT_BINARY_DIR}/test.raw','datac0',1,100,'awgn','bursts',3)\";
                            cd ${CMAKE_CURRENT_BINARY_DIR};
                            cat test.raw | ./src/ofdm_demod --mode datac0 --out /dev/null  --testframes --ldpc --verbose 1 --packetsperburst 1")
             set_tests_properties(test_OFDM_modem_datac0_octave_burst PROPERTIES PASS_REGULAR_EXPRESSION "Coded PER: 0.0000 Tpkts:     3")

    # DATAC1 C Tx, Octave Rx
    add_test(NAME test_OFDM_modem_datac1_octave
             COMMAND sh -c "cd ${CMAKE_CURRENT_BINARY_DIR};
                            ./src/ofdm_mod --mode datac1 --in /dev/zero --testframes 20 --verbose 1 --ldpc > test.raw;
                            cd ${CMAKE_CURRENT_SOURCE_DIR}/octave;
                            DISPLAY=\"\" octave-cli -qf --eval 'ofdm_ldpc_rx(\"${CMAKE_CURRENT_BINARY_DIR}/test.raw\",\"datac1\")'")
             set_tests_properties(test_OFDM_modem_datac1_octave PROPERTIES PASS_REGULAR_EXPRESSION "Coded PER: 0.0000 Pckts:     4")

    # DATAC3 C Tx, Octave Rx
    add_test(NAME test_OFDM_modem_datac3_octave
             COMMAND sh -c "cd ${CMAKE_CURRENT_BINARY_DIR};
                            ./src/ofdm_mod --mode datac3 --in /dev/zero --testframes 20 --verbose 1 --ldpc > test.raw;
                            cd ${CMAKE_CURRENT_SOURCE_DIR}/octave;
                            DISPLAY=\"\" octave-cli -qf --eval 'ofdm_ldpc_rx(\"${CMAKE_CURRENT_BINARY_DIR}/test.raw\",\"datac3\")'")
             set_tests_properties(test_OFDM_modem_datac3_octave PROPERTIES PASS_REGULAR_EXPRESSION "Coded PER: 0.0000 Pckts:     5")

    # DATAC1 C Tx, C Rx, uncoded
    add_test(NAME test_OFDM_modem_datac1
             COMMAND sh -c "cd ${CMAKE_CURRENT_BINARY_DIR}/src;
                            ./ofdm_mod   --mode datac1 --in  /dev/zero --testframes 10 --verbose 1 |
                            ./ofdm_demod --mode datac1 --out /dev/null --testframes --verbose 1")

    # DATAC1 C Tx, C Rx, coded
    add_test(NAME test_OFDM_modem_datac1_ldpc
             COMMAND sh -c "cd ${CMAKE_CURRENT_BINARY_DIR}/src;
                            ./ofdm_mod   --mode datac1 --in  /dev/zero --testframes 10 --ldpc --verbose 1 |
                            ./ofdm_demod --mode datac1 --out /dev/null  --testframes --ldpc --verbose 1")

    # DATAC0 C Tx, C Rx, coded, burst mode
    add_test(NAME test_OFDM_modem_datac0_ldpc_burst
             COMMAND sh -c "cd ${CMAKE_CURRENT_BINARY_DIR}/src;
                            ./ofdm_mod --mode datac0 --in /dev/zero --testframes 1 --verbose 1 --ldpc --bursts 3 |
                            ./ch - - --No -17 |
                            ./ofdm_demod --mode datac0 --out /dev/null --testframes --ldpc --verbose 2 --packetsperburst 1")

    # DATAC4 C Tx, Octave Rx, burst mode
    add_test(NAME test_OFDM_modem_datac4_octave
             COMMAND sh -c "cd ${CMAKE_CURRENT_BINARY_DIR};
                            ./src/ofdm_mod --mode datac4 --in /dev/zero --testframes 1 --verbose 1 --ldpc --bursts 5 > test.raw;
                            cd ${CMAKE_CURRENT_SOURCE_DIR}/octave;
                            DISPLAY=\"\" octave-cli -qf --eval 'ofdm_ldpc_rx(\"${CMAKE_CURRENT_BINARY_DIR}/test.raw\",\"datac4\",\"packetsperburst\",1)'")
             set_tests_properties(test_OFDM_modem_datac3_octave PROPERTIES PASS_REGULAR_EXPRESSION "Coded PER: 0.0000 Pckts:     5")

    # DATAC13 Octave Tx, C Rx, burst mode
    add_test(NAME test_OFDM_modem_datac13_octave
             COMMAND sh -c "cd ${CMAKE_CURRENT_SOURCE_DIR}/octave;
                            DISPLAY=\"\" octave-cli -qf --eval 'ofdm_ldpc_tx(\"${CMAKE_CURRENT_BINARY_DIR}/src/test.raw\",\"datac13\",1,3,\"awgn\",\"bursts\",5)';
                            cd ${CMAKE_CURRENT_BINARY_DIR}/src;
                            cat test.raw | ./ofdm_demod --mode datac13 --out /dev/null --testframes --ldpc --verbose 2 --packetsperburst 1")

    # DATAC14 Octave Tx, C Rx, burst mode
    add_test(NAME test_OFDM_modem_datac14_octave
             COMMAND sh -c "cd ${CMAKE_CURRENT_SOURCE_DIR}/octave;
                            DISPLAY=\"\" octave-cli -qf --eval 'ofdm_ldpc_tx(\"${CMAKE_CURRENT_BINARY_DIR}/src/test.raw\",\"datac14\",1,3,\"awgn\",\"bursts\",5)';
                            cd ${CMAKE_CURRENT_BINARY_DIR}/src;
                            cat test.raw | ./ofdm_demod --mode datac14 --out /dev/null --testframes --ldpc --verbose 2 --packetsperburst 1")

    # DATAC4 C Tx, C Rx, burst mode
    add_test(NAME test_OFDM_modem_datac4_ldpc_burst
             COMMAND sh -c "cd ${CMAKE_CURRENT_BINARY_DIR}/src;
                            ./ofdm_mod --mode datac4 --in /dev/zero --testframes 1 --verbose 1 --ldpc --bursts 10 |
                            ./ch - - --No -17 |
                            ./ofdm_demod --mode datac4 --out /dev/null --testframes --ldpc --verbose 2 --packetsperburst 1")

    # DATAC13 C Tx, C Rx, burst mode
    add_test(NAME test_OFDM_modem_datac13_ldpc_burst
             COMMAND sh -c "cd ${CMAKE_CURRENT_BINARY_DIR}/src;
                            ./ofdm_mod --mode datac13 --in /dev/zero --testframes 1 --verbose 1 --ldpc --bursts 10 |
                            ./ch - - --No -17 |
                            ./ofdm_demod --mode datac13 --out /dev/null --testframes --ldpc --verbose 2 --packetsperburst 1")

    # DATAC14 C Tx, C Rx, burst mode
    add_test(NAME test_OFDM_modem_datac14_ldpc_burst
             COMMAND sh -c "cd ${CMAKE_CURRENT_BINARY_DIR}/src;
                            ./ofdm_mod --mode datac14 --in /dev/zero --testframes 1 --verbose 1 --ldpc --bursts 10 |
                            ./ch - - --No -17 |
                            ./ofdm_demod --mode datac14 --out /dev/null --testframes --ldpc --verbose 2 --packetsperburst 1")

    # -------------------------------------------------------------------------
    #                                LDPC
    # -------------------------------------------------------------------------

    # tests ldpc_enc/ldpc_noise/ldpc_dec
    add_test(NAME test_ldpc_enc_dec
             COMMAND sh -c "cd ${CMAKE_CURRENT_BINARY_DIR}/src;
                            ./ldpc_enc /dev/zero - --sd --code HRA_112_112 --testframes 200 |
                            ./ldpc_noise - - 0.5 |
                            ./ldpc_dec - /dev/null --code HRA_112_112 --sd --testframes"
             )

    add_test(NAME test_ldpc_enc_dec_HRA_56_56
             COMMAND sh -c "cd ${CMAKE_CURRENT_BINARY_DIR}/src;
                            ./ldpc_enc /dev/zero - --sd --code HRA_56_56 --testframes 200 |
                            ./ldpc_noise - - 0.5 |
                            ./ldpc_dec - /dev/null --code HRA_56_56 --sd --testframes"
             )

    add_test(NAME test_ldpc_enc_dec_H_212_158
             COMMAND sh -c "cd ${CMAKE_CURRENT_BINARY_DIR}/src;
                            ./ldpc_enc /dev/zero - --sd --code H_212_158 --testframes 200 |
                            ./ldpc_noise - - -2.0 |
                            ./ldpc_dec - /dev/null --code H_212_158 --sd --testframes"
             )

    add_test(NAME test_ldpc_enc_dec_HRAb_396_504
             COMMAND sh -c "cd ${CMAKE_CURRENT_BINARY_DIR}/src;
                            ./ldpc_enc /dev/zero - --sd --code HRAb_396_504 --testframes 200 |
                            ./ldpc_noise - - -2.0 |
                            ./ldpc_dec - /dev/null --code HRAb_396_504 --sd --testframes"
             )

    add_test(NAME test_ldpc_enc_dec_H_256_768_22
             COMMAND sh -c "cd ${CMAKE_CURRENT_BINARY_DIR}/src;
                            ./ldpc_enc /dev/zero - --sd --code H_256_768_22 --testframes 200 |
                            ./ldpc_noise - - 3.0 |
                            ./ldpc_dec - /dev/null --code H_256_768_22 --sd --testframes"
             )

    add_test(NAME test_ldpc_enc_dec_H_256_512_4
             COMMAND sh -c "cd ${CMAKE_CURRENT_BINARY_DIR}/src;
                            ./ldpc_enc /dev/zero - --sd --code H_256_512_4 --testframes 200 |
                            ./ldpc_noise - - 0.5 |
                            ./ldpc_dec - /dev/null --code H_256_512_4 --sd --testframes"
             )

    add_test(NAME test_ldpc_enc_dec_HRAa_1536_512
             COMMAND sh -c "cd ${CMAKE_CURRENT_BINARY_DIR}/src;
                            ./ldpc_enc /dev/zero - --sd --code HRAa_1536_512 --testframes 200 |
                            ./ldpc_noise - - -2 |
                            ./ldpc_dec - /dev/null --code HRAa_1536_512 --sd --testframes"
             )

    add_test(NAME test_ldpc_enc_dec_H_128_256_5
             COMMAND sh -c "cd ${CMAKE_CURRENT_BINARY_DIR}/src;
                            ./ldpc_enc /dev/zero - --sd --code H_128_256_5 --testframes 200 |
                            ./ldpc_noise - - 0.5 |
                            ./ldpc_dec - /dev/null --code H_128_256_5 --sd --testframes"
             )

    add_test(NAME test_ldpc_enc_dec_H_4096_8192_3d
             COMMAND sh -c "cd ${CMAKE_CURRENT_BINARY_DIR}/src;
                            ./ldpc_enc /dev/zero - --sd --code H_4096_8192_3d --testframes 100 |
                            ./ldpc_noise - - 0.0 |
                            ./ldpc_dec - /dev/null --code H_4096_8192_3d --sd --testframes"
             )

    add_test(NAME test_ldpc_enc_dec_H_16200_9720
             COMMAND sh -c "cd ${CMAKE_CURRENT_BINARY_DIR}/src;
                            ./ldpc_enc /dev/zero - --sd --code H_16200_9720 --testframes 10 |
                            ./ldpc_noise - - 0.5 |
                            ./ldpc_dec - /dev/null --code H_16200_9720 --sd --testframes"
             )

    add_test(NAME test_ldpc_enc_dec_H_1024_2048_4f
             COMMAND sh -c "cd ${CMAKE_CURRENT_BINARY_DIR}/src;
                            ./ldpc_enc /dev/zero - --sd --code H_1024_2048_4f --testframes 100 |
                            ./ldpc_noise - - 0.0 |
                            ./ldpc_dec - /dev/null --code H_1024_2048_4f --sd --testframes"
             )

    add_test(NAME test_ldpc_enc_dec_H_2064_516_sparse
             COMMAND sh -c "cd ${CMAKE_CURRENT_BINARY_DIR}/src;
                            ./ldpc_enc /dev/zero - --sd --code H_2064_516_sparse --testframes 100 |
                            ./ldpc_noise - - -2.0 |
                            ./ldpc_dec - /dev/null --code H_2064_516_sparse --sd --testframes"
             )

    # -------------------------------------------------------------------------
    #                                FreeDV API
    # -------------------------------------------------------------------------

     add_test(NAME test_peak_levels
             COMMAND sh -c "cd ${CMAKE_CURRENT_SOURCE_DIR}/unittest;
                            PATH=$PATH:${CMAKE_CURRENT_BINARY_DIR}/src ./check_peak.sh")
             set_tests_properties(test_peak_levels PROPERTIES FAIL_REGULAR_EXPRESSION "FAIL")

    # -------------------------------------------------------------------------
    #                                FreeDV API memory leaks
    # -------------------------------------------------------------------------

if (NOT APPLE)

     add_test(NAME test_memory_leak_FreeDV_DATAC0_tx
             COMMAND sh -c "cd  ${CMAKE_CURRENT_BINARY_DIR}/src;
                            valgrind --leak-check=full --show-leak-kinds=all --track-origins=yes \
                            ./freedv_data_raw_tx --testframes 10 DATAC0 /dev/zero /dev/null")
             set_tests_properties(test_memory_leak_FreeDV_DATAC0_tx PROPERTIES PASS_REGULAR_EXPRESSION "ERROR SUMMARY: 0 errors")

     add_test(NAME test_memory_leak_FreeDV_DATAC1_tx
             COMMAND sh -c "cd  ${CMAKE_CURRENT_BINARY_DIR}/src;
                            valgrind --leak-check=full --show-leak-kinds=all --track-origins=yes \
                            ./freedv_data_raw_tx --testframes 10 DATAC1 /dev/zero /dev/null")
             set_tests_properties(test_memory_leak_FreeDV_DATAC1_tx PROPERTIES PASS_REGULAR_EXPRESSION "ERROR SUMMARY: 0 errors")

     add_test(NAME test_memory_leak_FreeDV_DATAC3_tx
             COMMAND sh -c "cd  ${CMAKE_CURRENT_BINARY_DIR}/src;
                            valgrind --leak-check=full --show-leak-kinds=all --track-origins=yes \
                            ./freedv_data_raw_tx --testframes 10 DATAC3 /dev/zero /dev/null")
             set_tests_properties(test_memory_leak_FreeDV_DATAC3_tx PROPERTIES PASS_REGULAR_EXPRESSION "ERROR SUMMARY: 0 errors")

     add_test(NAME test_memory_leak_FreeDV_DATAC4_tx
             COMMAND sh -c "cd  ${CMAKE_CURRENT_BINARY_DIR}/src;
                            valgrind --leak-check=full --show-leak-kinds=all --track-origins=yes \
                            ./freedv_data_raw_tx --testframes 10 DATAC4 /dev/zero /dev/null")
             set_tests_properties(test_memory_leak_FreeDV_DATAC4_tx PROPERTIES PASS_REGULAR_EXPRESSION "ERROR SUMMARY: 0 errors")

     add_test(NAME test_memory_leak_FreeDV_DATAC13_tx
             COMMAND sh -c "cd  ${CMAKE_CURRENT_BINARY_DIR}/src;
                            valgrind --leak-check=full --show-leak-kinds=all --track-origins=yes \
                            ./freedv_data_raw_tx --testframes 10 DATAC13 /dev/zero /dev/null")
             set_tests_properties(test_memory_leak_FreeDV_DATAC13_tx PROPERTIES PASS_REGULAR_EXPRESSION "ERROR SUMMARY: 0 errors")

     add_test(NAME test_memory_leak_FreeDV_DATAC14_tx
             COMMAND sh -c "cd  ${CMAKE_CURRENT_BINARY_DIR}/src;
                            valgrind --leak-check=full --show-leak-kinds=all --track-origins=yes \
                            ./freedv_data_raw_tx --testframes 10 DATAC14 /dev/zero /dev/null")
             set_tests_properties(test_memory_leak_FreeDV_DATAC14_tx PROPERTIES PASS_REGULAR_EXPRESSION "ERROR SUMMARY: 0 errors")

endif(NOT APPLE)

    # -------------------------------------------------------------------------
    #                                Codec 2 modes
    # -------------------------------------------------------------------------

     add_test(NAME test_codec2_mode_dot_c2
             COMMAND sh -c "./c2enc 700C ${CMAKE_CURRENT_SOURCE_DIR}/raw/hts1a.raw hts1a.c2 && ./c2dec 1600 hts1a.c2 /dev/null"
             WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/src
             )
             set_tests_properties(test_codec2_mode_dot_c2 PROPERTIES PASS_REGULAR_EXPRESSION "mode 8")

     add_test(NAME test_codec2_mode_3200
             COMMAND sh -c "./c2enc 3200 ${CMAKE_CURRENT_SOURCE_DIR}/raw/hts1a.raw - | ./c2dec 3200 - - | sox -t .s16 -r 8000 - hts1a_3200.wav"
             WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/src
             )
     add_test(NAME test_codec2_mode_2400
             COMMAND sh -c "./c2enc 2400 ${CMAKE_CURRENT_SOURCE_DIR}/raw/hts1a.raw - | ./c2dec 2400 - - | sox -t .s16 -r 8000 - hts1a_2400.wav"
             WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/src
             )
     add_test(NAME test_codec2_mode_1400
             COMMAND sh -c "./c2enc 1400 ${CMAKE_CURRENT_SOURCE_DIR}/raw/hts1a.raw - | ./c2dec 1400 - - | sox -t .s16 -r 8000 - hts1a_1400.wav"
             WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/src
             )
     add_test(NAME test_codec2_mode_1300
             COMMAND sh -c "./c2enc 1300 ${CMAKE_CURRENT_SOURCE_DIR}/raw/hts1a.raw - | ./c2dec 1300 - - | sox -t .s16 -r 8000 - hts1a_1300.wav"
             WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/src
             )
     add_test(NAME test_codec2_mode_1200
             COMMAND sh -c "./c2enc 1200 ${CMAKE_CURRENT_SOURCE_DIR}/raw/hts1a.raw - | ./c2dec 1200 - - | sox -t .s16 -r 8000 - hts1a_1200.wav"
             WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/src
             )
     add_test(NAME test_codec2_mode_700C
             COMMAND sh -c "./c2enc 700C ${CMAKE_CURRENT_SOURCE_DIR}/raw/hts1a.raw - | ./c2dec 700C - - | sox -t .s16 -r 8000 - hts1a_700C.wav"
             WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/src
             )

     add_test(NAME test_vq_mbest
             COMMAND sh -c "./tvq_mbest; \
                            cat target.f32 | \
                            ./vq_mbest -k 4 -q vq1.f32,vq2.f32 --st 1 --en 2 --mbest 2 -v > /dev/null;"
             WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/unittest
             )
             set_tests_properties(test_vq_mbest PROPERTIES PASS_REGULAR_EXPRESSION "MSE: 0.00")

     add_test(NAME test_700c_eq
             COMMAND sh -c "cd ${CMAKE_CURRENT_SOURCE_DIR}/unittest;
                            PATH=$PATH:${CMAKE_CURRENT_BINARY_DIR}/src ./test_700c_eq.sh")

     # ---------------------------------------------------------
     # FreeDV API raw data
     # ---------------------------------------------------------

     # Burst mode with test frames: 3 bursts, each burst is two frames long
     add_test(NAME test_freedv_data_raw_ofdm_datac0_burst
             COMMAND sh -c "cd ${CMAKE_CURRENT_BINARY_DIR}/src;
                            ./freedv_data_raw_tx --framesperburst 2 --bursts 3 --testframes 6 DATAC0 /dev/zero - |
                            ./freedv_data_raw_rx --framesperburst 2 --testframes DATAC0 - /dev/null --vv")
             set_tests_properties(test_freedv_data_raw_ofdm_datac0_burst PROPERTIES PASS_REGULAR_EXPRESSION "Coded FER: 0.0000 Tfrms:     6 Tfers:     0")

      add_test(NAME test_freedv_data_raw_ofdm_data_custom
             COMMAND sh -c "cd ${CMAKE_CURRENT_BINARY_DIR}/src;
                            ./freedv_data_raw_tx --bursts 3 --testframes 3 custom /dev/zero - |
                            ./freedv_data_raw_rx --testframes custom - /dev/null --vv")
             set_tests_properties(test_freedv_data_raw_ofdm_data_custom PROPERTIES PASS_REGULAR_EXPRESSION "Coded FER: 0.0000 Tfrms:     3 Tfers:     0")

     # Burst mode with data file I/O:
     add_test(NAME test_freedv_data_raw_ofdm_datac0_burst_file
             COMMAND sh -c "cd ${CMAKE_CURRENT_BINARY_DIR}/src;
                            head -c $((14*10)) </dev/urandom > binaryIn.bin;
                            ./freedv_data_raw_tx DATAC0 binaryIn.bin - --bursts 10 |
                            ./freedv_data_raw_rx DATAC0 - binaryOut.bin  -v;
                            diff binaryIn.bin binaryOut.bin")

     add_test(NAME test_freedv_data_raw_ofdm_datac1_burst_file
             COMMAND sh -c "cd ${CMAKE_CURRENT_BINARY_DIR}/src;
                            head -c $((510*10)) </dev/urandom > binaryIn.bin;
                            ./freedv_data_raw_tx DATAC1 binaryIn.bin - --bursts 10 |
                            ./freedv_data_raw_rx DATAC1 - binaryOut.bin -v;
                            diff binaryIn.bin binaryOut.bin")

     add_test(NAME test_freedv_data_raw_ofdm_datac3_burst_file
             COMMAND sh -c "cd ${CMAKE_CURRENT_BINARY_DIR}/src;
                            head -c $((126*10)) </dev/urandom > binaryIn.bin;
                            ./freedv_data_raw_tx DATAC3 binaryIn.bin - --bursts 10 |
                            ./freedv_data_raw_rx DATAC3 - binaryOut.bin -v;
                            diff binaryIn.bin binaryOut.bin")

     add_test(NAME test_freedv_data_raw_ofdm_datac4_burst_file
             COMMAND sh -c "cd ${CMAKE_CURRENT_BINARY_DIR}/src;
                            head -c $((54*10)) </dev/urandom > binaryIn.bin;
                            ./freedv_data_raw_tx DATAC4 binaryIn.bin - --bursts 10 |
                            ./freedv_data_raw_rx DATAC4 - binaryOut.bin -v;
                            diff binaryIn.bin binaryOut.bin")

     add_test(NAME test_freedv_data_raw_ofdm_datac13_burst_file
             COMMAND sh -c "cd ${CMAKE_CURRENT_BINARY_DIR}/src;
                            head -c $((14*10)) </dev/urandom > binaryIn.bin;
                            ./freedv_data_raw_tx DATAC13 binaryIn.bin - --bursts 10 |
                            ./freedv_data_raw_rx DATAC13 - binaryOut.bin -v;
                            diff binaryIn.bin binaryOut.bin")

     add_test(NAME test_freedv_data_raw_ofdm_datac14_burst_file
             COMMAND sh -c "cd ${CMAKE_CURRENT_BINARY_DIR}/src;
                            head -c $((3*10)) </dev/urandom > binaryIn.bin;
                            ./freedv_data_raw_tx DATAC14 binaryIn.bin - --bursts 10 |
                            ./freedv_data_raw_rx DATAC14 - binaryOut.bin -v;
                            diff binaryIn.bin binaryOut.bin")

     # ---------------------------------------------------------
     # tests for demos
     # ---------------------------------------------------------

     add_test(NAME test_demo_c2demo
             COMMAND sh -c "cd ${CMAKE_CURRENT_BINARY_DIR};
                             ./demo/c2demo ../raw/hts1a.raw hts1a_out.raw;
                             ls -l hts1a_out.raw")
             set_tests_properties(test_demo_c2demo PROPERTIES PASS_REGULAR_EXPRESSION "48000")

      add_test(NAME test_demo_datac1
             COMMAND sh -c "cd ${CMAKE_CURRENT_BINARY_DIR};
                            head -c $((510*10)) </dev/urandom > binaryIn.bin;
                            cat binaryIn.bin | ./demo/freedv_datac1_tx | 
                            ./demo/freedv_datac1_rx > binaryOut.bin;
                            diff binaryIn.bin binaryOut.bin")

      # test Rx of two modes in parallel, with AWGN noise and sample clock offsets
      add_test(NAME test_demo_datac0c1
             COMMAND sh -c "cd ${CMAKE_CURRENT_BINARY_DIR};
                            ./demo/freedv_datac0c1_tx | 
                            ./src/ch - - --No -24 -f 20 | 
                            sox -t .s16 -c 1 -r 8000 - -t .s16 -c 1 -r 8008 - | 
                            ./demo/freedv_datac0c1_rx")
           set_tests_properties(test_demo_datac0c1 PROPERTIES PASS_REGULAR_EXPRESSION "DATAC0 Frames: 10 DATAC1 Frames: 10")

    # Set common properties for tests that need Octave/CML
    set_tests_properties(
        test_CML_ldpcut
        test_CML_ldpcut_one_stuffing
        test_OFDM_modem_octave_port
        test_OFDM_modem_octave_port_Nc_31
        test_OFDM_modem_octave_datac0_mpp_coded
        test_OFDM_modem_datac0_octave_burst
        test_OFDM_modem_datac1_octave
        test_OFDM_modem_datac3_octave
        test_OFDM_modem_datac4_octave
        test_OFDM_modem_datac13_octave
        test_OFDM_modem_datac14_octave
        test_OFDM_modem_datac0_compression
        PROPERTIES
        ENVIRONMENT "CML_PATH=${CMAKE_CURRENT_BINARY_DIR}/cml"
    )
endif(UNITTEST)
