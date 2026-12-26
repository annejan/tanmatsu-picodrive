#!/bin/sh
# Code size as RV32 without a cross build of the app: compile every file of a
# host build log again with the badge's compiler, then sum the objects per
# folder and make one trial link that keeps only what retro_* reaches.
# Usage: rv32-objects.sh <host build folder> <build log> <out folder> [-O2|-Os]
set -u
src=$(cd "$1" && pwd); log=$(realpath "$2"); out=$(realpath -m "$3"); opt=${4:--O2}
RV=$(ls -d "$HOME"/.espressif/tools/riscv32-esp-elf/*/riscv32-esp-elf/bin | tail -1)/riscv32-esp-elf
ARCH="-march=rv32imafc_zicsr_zifencei -mabi=ilp32f"
mkdir -p "$out/stubinc/sys"; : > "$out/fail.txt"; : > "$out/objs.txt"
# The libretro frontend wants mmap; the badge port will not use that file, but it
# is the root of the trial link, so give it a header to compile against.
cat > "$out/stubinc/sys/mman.h" <<'H'
#include <stddef.h>
#define PROT_READ 1
#define PROT_WRITE 2
#define PROT_EXEC 4
#define MAP_PRIVATE 2
#define MAP_ANONYMOUS 0x20
#define MAP_ANON MAP_ANONYMOUS
#define MAP_FIXED 0x10
#define MAP_SHARED 1
#define MAP_FAILED ((void *)-1)
#define MREMAP_MAYMOVE 1
void *mmap(void *, size_t, int, int, int, long);
int munmap(void *, size_t);
int mprotect(void *, size_t, int);
void *mremap(void *, size_t, size_t, int, ...);
H
cd "$src"
grep -E '^cc -c -o' "$log" | while read -r _ _ obj file rest; do
	obj=${obj#-o}
	rest=$(printf '%s' "$rest" | sed -e 's/ -fPIC//g; s/ -flto[^ ]*//g; s/ -O3//g; s/ -g / /g; s/-DUSE_LIBRETRO_VFS//')
	mkdir -p "$out/$(dirname "$obj")"
	if eval taskset -c 10 "$RV-gcc" -c -o "$out/$obj" "$file" $rest $opt $ARCH \
		-ffunction-sections -fdata-sections -fno-strict-aliasing -w -I "$out/stubinc" 2>"$out/err.tmp"; then
		echo "$out/$obj" >> "$out/objs.txt"
	else
		echo "$file: $(grep -m1 error "$out/err.tmp")" >> "$out/fail.txt"
	fi
done
echo "compiled $(wc -l < "$out/objs.txt"), failed $(wc -l < "$out/fail.txt")"
cd "$out"
"$RV-size" $(cat objs.txt) | awk 'NR>1 {n=split($6,p,"/"); d=$6; sub(/\/[^\/]+$/,"",d); sub(".*/rv32[^/]*/","",d); t[d]+=$1; da[d]+=$2; b[d]+=$3}
	END {for (d in t) printf "%9d %8d %8d  %s\n", t[d], da[d], b[d], d}' | sort -k4
printf 'void retro_init(void);void retro_run(void);int retro_load_game(void*);int retro_serialize(void*,unsigned);int retro_unserialize(void*,unsigned);void retro_set_environment(void*);void retro_reset(void);int main(void){retro_set_environment(0);retro_init();retro_load_game(0);retro_run();retro_reset();retro_serialize(0,0);return retro_unserialize(0,0);}' > trial_main.c
"$RV-gcc" $ARCH -c trial_main.c -o trial_main.o
"$RV-gcc" $ARCH -nostdlib -nostartfiles -Wl,--gc-sections,-e,main,--unresolved-symbols=ignore-all \
	-o trial.elf trial_main.o $(cat objs.txt) 2>link.err
echo "trial link (gc-sections, no C library):"; "$RV-size" trial.elf
