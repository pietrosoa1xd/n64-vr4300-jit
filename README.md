# N64 VR4300 JIT — Fase 2

Este incremento preserva os arquivos e o executável da Fase 1 e acrescenta um decodificador comum, um interpretador de referência, um emissor ARM64, um compilador híbrido de blocos e invalidação de cache por escrita na DRAM.

## Estrutura

- `cpu/decoder.*`: decodificação dos formatos R, I e J do subconjunto implementado.
- `cpu/interpreter.*`: execução de referência, DRAM big-endian limitada, alinhamento, overflow, exceções síncronas e delay slots.
- `jit/arm64_emitter.*`: codificação das operações AArch64 usadas pelo caminho nativo.
- `jit/jit_compiler.*`: blocos compilados; emite diretamente operações inteiras sem traps e encaminha operações com exceções, memória ou fluxo de controle ao interpretador.
- `jit/code_cache.*`: cache PC→bloco com invalidação de intervalos de código após stores observados.
- `tests/`: testes do interpretador e diferenciais/JIT para Android ARM64.
- Arquivos na raiz: implementação executável da Fase 1 mantida como referência.

## Instruções

O interpretador implementa `ADD`, `ADDU`, `ADDI`, `ADDIU`, `SUB`, `SUBU`, `AND`, `OR`, `XOR`, `NOR`, `SLT`, `SLTU`, `SLL`, `SRL`, `SRA`, `LW`, `SW`, `LB`, `LBU`, `LH`, `LHU`, `SB`, `SH`, `BEQ`, `BNE`, `BLEZ`, `BGTZ`, `J`, `JAL`, `JR` e `JALR`.

O JIT emite ARM64 diretamente para `ADDU`, `ADDIU`, `SUBU`, `AND`, `OR`, `XOR`, `NOR`, `SLT`, `SLTU`, `SLL`, `SRL` e `SRA`. Blocos que contenham outras instruções usam uma chamada ARM64 para o interpretador de referência. Isso mantém resultados e exceções consistentes enquanto a cobertura nativa cresce; portanto, as demais instruções estão funcionalmente disponíveis no caminho JIT, mas ainda não são traduzidas para operações ARM64 individuais.

## Modelo e limitações atuais

- A RAM é uma janela DRAM limitada, endereçada por offsets a partir de zero. A tradução de endereços virtuais do N64, TLB, MMIO e mapa completo de memória não fazem parte desta fase.
- `JitCodeCache::get_or_compile` recebe o PC guest e o endereço relativo à DRAM de onde as palavras do bloco foram obtidas. O chamador deve anexar a cache a cada contexto que possa escrever nessa DRAM.
- `ADD`, `ADDI` e `SUB` geram exceção de overflow; acesso desalinhado gera Address Error; leitura/escrita fora da DRAM gera Bus Data Error. O estado CP0 mínimo registra Status/EXL/BEV, Cause, EPC e BadVAddr; os vetores de exceção usam os endereços canônicos de 64 bits do VR4300 ([manual, p. 181](https://datasheets.chipdb.org/NEC/Vr-Series/Vr43xx/U10504EJ7V0UMJ1.pdf)).
- Um branch ou salto executa uma instrução de delay slot. Transferência de controle dentro de delay slot é tratada deterministicamente como Reserved Instruction para evitar comportamento indefinido no protótipo.
- Não estão implementados CP0 instructions, exceções de TLB/interrupt, FPU, LL/SC, multiplicação/divisão, nem o conjunto completo MIPS III.

## Build Android ARM64

PowerShell, com Android SDK e NDK instalados:

```powershell
$sdk = "$env:LOCALAPPDATA\Android\Sdk"
$cmake = "$sdk\cmake\4.1.2\bin\cmake.exe"
$ndkToolchain = "$sdk\ndk\30.0.16248370\build\cmake\android.toolchain.cmake"

& $cmake -S . -B build-arm64 -G Ninja `
  -DCMAKE_MAKE_PROGRAM="$sdk\cmake\4.1.2\bin\ninja.exe" `
  -DCMAKE_TOOLCHAIN_FILE="$ndkToolchain" `
  -DANDROID_ABI=arm64-v8a `
  -DANDROID_PLATFORM=android-21 `
  -DCMAKE_BUILD_TYPE=Release

& $cmake --build build-arm64 --config Release
```

## Executar no Android com ADB

```powershell
$sdk = "$env:LOCALAPPDATA\Android\Sdk"
$adb = "$sdk\platform-tools\adb.exe"

& $adb devices -l
& $adb push build-arm64/n64_phase2_tests /data/local/tmp/n64_phase2_tests
& $adb shell chmod 755 /data/local/tmp/n64_phase2_tests
& $adb shell /data/local/tmp/n64_phase2_tests

& $adb push build-arm64/n64_vr4300_jit /data/local/tmp/n64_vr4300_jit
& $adb shell chmod 755 /data/local/tmp/n64_vr4300_jit
& $adb shell /data/local/tmp/n64_vr4300_jit
```

## Testes portáveis do interpretador

Em um prompt Windows com compilador C++20 e CMake disponíveis:

```powershell
cmake -S . -B build-host -DN64_BUILD_INTERPRETER_TESTS=ON
cmake --build build-host --config Release
ctest --test-dir build-host -C Release --output-on-failure
```
