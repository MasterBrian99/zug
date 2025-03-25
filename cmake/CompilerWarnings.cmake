# Strict compiler warning configuration for Clang and GCC.
#
# Applies to all first-party Zug targets. Vendored third-party targets
# (Unity) are intentionally excluded: upstream code is compiled without
# these flags and must not be modified to satisfy project warnings.

set(ZUG_C_WARNING_FLAGS
    -Wall
    -Wextra
    -Wpedantic
    -Wshadow
    -Wconversion
    -Wsign-conversion
    -Wstrict-prototypes
    -Wmissing-prototypes
    -Wmissing-declarations
    -Wformat=2
    -Wundef
    -Wcast-qual
    -Wwrite-strings
    -Wswitch-enum
    -Wdouble-promotion
    -Wnull-dereference)

function(zug_apply_warnings target)
  target_compile_options(${target} PRIVATE ${ZUG_C_WARNING_FLAGS})
  if(ZUG_WARNINGS_AS_ERRORS)
    target_compile_options(${target} PRIVATE -Werror)
  endif()
endfunction()
