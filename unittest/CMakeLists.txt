add_definitions(-DFLOATING_POINT -DVAR_ARRAYS)
include_directories(../src)

add_definitions(-DMODEMPROBE_ENABLE -DXXXXX)

add_definitions(-D__UNITTEST__)

add_executable(tnewamp1 tnewamp1.c ../src/quantise.c ../src/newamp1.c ../src/mbest.c ../src/kiss_fft.c ../src/sine.c ../src/nlp.c ../src/dump.c ../src/octave.c ${CODEBOOKS})
target_link_libraries(tnewamp1 codec2)

add_executable(tlsp tlsp.c ../src/sd.c)
target_link_libraries(tlsp codec2 m)

add_executable(tsynth tsynth.c)
target_link_libraries(tsynth codec2 m)

add_executable(tanalysis tanalysis.c)
target_link_libraries(tanalysis codec2 m)

add_executable(tquant tquant.c)
target_link_libraries(tquant codec2 m)

add_executable(tnlp tnlp.c)
target_link_libraries(tnlp codec2 m)

add_executable(tcodec2 tcodec2.c)
target_link_libraries(tcodec2 codec2 m)

add_executable(tinstances tinstances.c)
target_link_libraries(tinstances codec2)

add_executable(tvq_mbest tvq_mbest.c)

add_executable(thash thash.c)
target_link_libraries(thash codec2 m)

add_executable(vq_mbest vq_mbest.c)
target_link_libraries(vq_mbest codec2)

# HF data mode test programs and setup: CML, fading files, GNU Octave
if(HF_DATA)

    add_executable(tofdm tofdm.c ../src/octave.c)
    target_link_libraries(tofdm m codec2)

    add_executable(tofdm_acq tofdm_acq.c ../src/octave.c)
    target_link_libraries(tofdm_acq m codec2)

    add_executable(tquisk_filter tquisk_filter.c)
    target_link_libraries(tquisk_filter codec2)

    add_executable(mksine mksine.c)
    target_link_libraries(mksine m)

    add_executable(tesno_est tesno_est.c)
    target_link_libraries(tesno_est m codec2)

    # Build CML as part of unit test setup
    find_program(OCTAVE_CMD octave-cli REQUIRED)
    message("Octave command: ${OCTAVE_CMD}")

    include(ExternalProject)
    set(CML_PATH ${CMAKE_CURRENT_BINARY_DIR}/../cml)
    ExternalProject_Add(cml
       GIT_REPOSITORY https://github.com/drowe67/cml.git
       SOURCE_DIR ${CML_PATH}
       BUILD_IN_SOURCE 1
       CONFIGURE_COMMAND true # No configuration required
       BUILD_COMMAND cd ${CMAKE_CURRENT_BINARY_DIR}/../cml && make
       INSTALL_COMMAND true # No installation required
    )

    # Create fading files (used for channel simulation) as part of unit test setup
    add_custom_target(fading_files ALL
      DEPENDS ${CMAKE_CURRENT_BINARY_DIR}/fast_fading_samples.float
      DEPENDS ${CMAKE_CURRENT_BINARY_DIR}/faster_fading_samples.float
      )
    add_custom_command(
      OUTPUT  ${CMAKE_CURRENT_BINARY_DIR}/fast_fading_samples.float
      OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/faster_fading_samples.float
      COMMAND cd ${CMAKE_CURRENT_SOURCE_DIR} && ./fading_files.sh ${CMAKE_CURRENT_BINARY_DIR}
    )

endif(HF_DATA)
