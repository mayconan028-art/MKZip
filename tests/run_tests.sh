#!/bin/sh
# Compila o MKZip com o g++ do PC (Platform simulada) e roda os testes.
# Uso: tests/run_tests.sh [pasta-das-capturas]
# SE7EN_SAMPLE_7Z=/caminho/arquivo.7z inclui uma amostra 7z real (opcional).
set -e
cd "$(dirname "$0")/.."

BUILD=tests/build
mkdir -p "$BUILD"
export SE7EN_TEST_ROOT="$(mktemp -d /tmp/se7enzip-test-XXXXXX)"
echo "raiz de teste: $SE7EN_TEST_ROOT"

INC="-Isrc -Ithird_party/zlib -Ithird_party/lzma -Ithird_party/unrar -Ithird_party/minimp3"
# fontes do app em C++03 (o compilador do Xbox 360 é antigo), com avisos
for f in App Ui Gfx FontData Extract Split Files Fmt_Zip Fmt_Tar Fmt_7z Fmt_Rar Media Player Celular Log Sound TextFile; do
    g++ -std=gnu++03 -Wall -Wextra -Wno-unused-parameter -O1 $INC -c "src/$f.cpp" -o "$BUILD/$f.o"
done
for f in adler32 crc32 inffast inflate inftrees zutil; do
    gcc -O1 $INC -c "third_party/zlib/$f.c" -o "$BUILD/zlib-$f.o"
done
for f in 7zArcIn 7zBuf 7zBuf2 7zCrc 7zCrcOpt 7zDec 7zStream Bcj2 Bra Bra86 BraIA64 \
         Delta Lzma2Dec LzmaDec Ppmd7 Ppmd7Dec; do
    gcc -O1 $INC -c "third_party/lzma/$f.c" -o "$BUILD/lzma-$f.o"
done
g++ -std=gnu++11 -O1 -w $INC -c tests/unrar_linux.cpp -o "$BUILD/unrar.o"
g++ -std=gnu++11 -Wall -O1 $INC -c tests/Platform_Linux.cpp -o "$BUILD/Platform_Linux.o"
g++ -std=gnu++11 -Wall -O1 $INC -c tests/test_main.cpp -o "$BUILD/test_main.o"
# v4: intercepta open/read/lseek/stat... para o UnRAR ler o RAR dividido
# bruto concatenado, como o xbox_posix.cpp faz no Xbox (ver o arquivo)
g++ -std=gnu++11 -Wall -O1 $INC -c tests/unrar_wrap_linux.cpp -o "$BUILD/unrar_wrap_linux.o"
WRAP="-Wl,--wrap,open -Wl,--wrap,__open_2 -Wl,--wrap,read -Wl,--wrap,write \
      -Wl,--wrap,lseek -Wl,--wrap,close -Wl,--wrap,fstat -Wl,--wrap,stat \
      -Wl,--wrap,lstat -Wl,--wrap,access"
g++ "$BUILD"/*.o $WRAP -lpthread -o "$BUILD/se7en_tests"

python3 tests/make_samples.py
"$BUILD/se7en_tests" "$@"
