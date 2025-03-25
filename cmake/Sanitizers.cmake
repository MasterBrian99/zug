# Sanitizer and coverage instrumentation for Zug targets.
#
# ASan and TSan must never be combined. ZUG_SANITIZER_TYPE selects the
# combination: "asan-ubsan" or "tsan".

function(zug_apply_sanitizers target)
  if(ZUG_ENABLE_COVERAGE)
    target_compile_options(${target} PRIVATE --coverage -O0 -g)
    target_link_options(${target} PRIVATE --coverage)
  endif()

  if(NOT ZUG_ENABLE_SANITIZERS)
    return()
  endif()

  if(ZUG_SANITIZER_TYPE STREQUAL "asan-ubsan")
    set(_san_flags -fsanitize=address,undefined -fno-sanitize-recover=all
                   -fno-omit-frame-pointer)
  elseif(ZUG_SANITIZER_TYPE STREQUAL "tsan")
    set(_san_flags -fsanitize=thread -fno-sanitize-recover=all)
  else()
    message(FATAL_ERROR "Unknown ZUG_SANITIZER_TYPE: ${ZUG_SANITIZER_TYPE}")
  endif()

  target_compile_options(${target} PRIVATE -O1 -g ${_san_flags})
  target_link_options(${target} PRIVATE ${_san_flags})
endfunction()
