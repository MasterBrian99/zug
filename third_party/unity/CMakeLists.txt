add_library(unity STATIC src/unity.c)
target_include_directories(unity PUBLIC src)

# Vendored upstream code: compiled without project warning flags and
# excluded from project formatting. See README.md in this directory.
