#!/usr/bin/env bash
# Extra offline Linux/WSL checks after tools/build_all.py. Outputs stay under build/linux/.
set -euo pipefail
cd "$(dirname "$0")/.."
export LC_ALL=C
sdk="${MPC_SDK:-$(cd ../.. && pwd)}"
sdk="$(cd "$sdk" && pwd)"
cxx="${CXX:-g++}"
out="$PWD/build/linux"
arm="build/GreasyCratez - VST - ChipCore/VST/chipcore-arm32.so"
[[ -s "$arm" ]] || { echo "Missing $arm; run python tools/build_all.py first." >&2; exit 1; }
mkdir -p "$out"

echo "== ARM32 ABI: actual library and libc imports"
readelf -h "$arm" > "$out/arm32-header.txt"
grep -Eq 'Class:[[:space:]]+ELF32' "$out/arm32-header.txt"
grep -Eq 'Machine:[[:space:]]+ARM$' "$out/arm32-header.txt"
readelf --wide --dyn-syms "$arm" > "$out/arm32-symbols.txt"
if grep -E '[[:space:]]UND[[:space:]]+(__[fl]?xstat|[fl]?stat)(64)?(@|[[:space:]]|$)' "$out/arm32-symbols.txt"; then
    echo "Unexpected struct-passing stat import: inspect the symbol's armhf libc ABI." >&2
    exit 1
fi

san=(-std=c++17 -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all
     -Wall -Wextra -I. -Icore -I"$sdk/framework")
echo "== Portable console, PSG and instrument tests (ASan + UBSan)"
for test in console_test psg_test instrument_test; do
    "$cxx" "${san[@]}" -no-pie "tests/$test.cpp" -o "$out/$test"
    "$out/$test" 2>&1 | tee "$out/$test.log"
done

echo "== Sanitized Linux plugin: preset/audio parity and the SDK host load sequence"
"$cxx" "${san[@]}" -fPIC -shared -fvisibility=hidden src/*.cpp -o "$out/chipcore.so"
"$cxx" "${san[@]}" -no-pie tests/mpc_parity.cpp -ldl -o "$out/mpc_parity"
"$out/mpc_parity" "$out/chipcore.so" 2>&1 | tee "$out/mpc_parity.log"
"$cxx" "${san[@]}" -no-pie "$sdk/tools/host-sim/host_sim.cpp" -ldl -o "$out/host_sim"
"$out/host_sim" "$out/chipcore.so" test --playing --notes 52,59,64 --wav "$out/host.wav" 2>&1 | tee "$out/host_sim.log"
grep -q '^Result: PASS' "$out/host_sim.log"
echo "== all Linux checks passed"
