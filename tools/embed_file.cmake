# Writes OUT, a C file holding the file IN as `const unsigned char NAME[]`
# and `const unsigned long NAME_size`. Run by CMakeLists.txt at build time.
file(READ "${IN}" hex HEX)
string(LENGTH "${hex}" n)
math(EXPR n "${n} / 2")
string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," hex "${hex}")
file(WRITE "${OUT}.tmp" "const unsigned char ${NAME}[] = {${hex}};\nconst unsigned long ${NAME}_size = ${n}u;\n")
file(COPY_FILE "${OUT}.tmp" "${OUT}" ONLY_IF_DIFFERENT)
