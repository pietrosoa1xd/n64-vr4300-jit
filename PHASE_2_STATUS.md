# Estado da Fase 2

## Etapas

| Etapa | Estado | Resultado |
|---|---|---|
| A — auditoria | Concluída | [AUDIT_PHASE_2.md](AUDIT_PHASE_2.md) registra a leitura integral da Fase 1 e as lacunas arquiteturais. |
| B — decoder/contexto | Implementada | Decoder comum, estado CP0 mínimo, DRAM limitada e estado de delay slot. |
| C — interpretador | Implementada | 31 instruções inteiras, acesso big-endian, overflow, alinhamento, exceções e PC/delay slots. |
| D — testes do interpretador | Executados | Casos de borda em `tests/interpreter_tests.cpp` passaram no binário ARM64 no POCO X6 Pro. |
| E — JIT ARM64 | Implementada em modo híbrido | 12 instruções têm emissão nativa direta; o restante usa o interpretador como caminho lento correto. |
| F — testes diferenciais | Executados | Comparação de registradores, PC, exceções e memória passou no POCO X6 Pro. |
| G — build Android | Compilação concluída | NDK 30.0.16248370, API 21, `arm64-v8a`, Release; ambos os alvos foram compilados sem warnings. |
| G — execução em dispositivo | Concluída | `n64_phase2_tests` passou no POCO X6 Pro (modelo `2311DRK48I`, ABI `arm64-v8a`). |

## Evidência coletada

- `cmake --build build --config Release` recompilou `n64_vr4300_jit` e `n64_phase2_tests` com saída 0.
- `llvm-readelf -h build/n64_phase2_tests` identificou ELF64, `DYN` e `AArch64`.
- `adb push build/n64_phase2_tests /data/local/tmp/n64_phase2_tests`, `adb shell chmod 755 /data/local/tmp/n64_phase2_tests` e a execução do binário retornaram `Phase 2 tests passed` no aparelho conectado.
- O assembler e o disassembler LLVM do NDK conferiram os encodings AArch64 usados para ALU, comparação, shifts, load/store do contexto, prólogo/epílogo e chamada indireta.
- A revisão final encontrou vetores de exceção zero-extendidos; foram corrigidos para os endereços canônicos de 64 bits indicados pelo manual do VR4300, p. 181. A lista do README e o decoder cobrem os mesmos 31 opcodes implementados.
- A falha original era uma fixture incorreta: o teste chamava `BNE` com `$1=9` e `$2=10`, portanto o branch era tomado. O teste agora define `$1=$2` no caso não tomado e também cobre um `BNE` tomado com deslocamento negativo, verificando a execução do delay slot.
- A primeira execução completa revelou outra fixture incorreta no teste JIT: `ADDIU r2,r1,22` fazia `r2=42` antes de somá-lo novamente a `r1`. A instrução foi ajustada para usar `$zero`, preservando a intenção de validar `20+22=42`.

Os comandos de build e ADB estão em [README.md](README.md).
