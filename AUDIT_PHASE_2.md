# Auditoria da Fase 1 — N64 VR4300 JIT

## Escopo e evidência

Revisei integralmente os sete arquivos-fonte da Fase 1, o cache CMake e o executável existente. O comando `cmake --build outputs/n64-vr4300-jit/build --config Release` retornou `ninja: no work to do`; `llvm-readelf` identificou o artefato como ELF64 AArch64. O cache aponta para NDK 30.0.16248370, ABI `arm64-v8a` e API 21. O ADB está instalado, porém `adb devices -l` não listou nenhum dispositivo nesta sessão. O resultado no POCO X6 Pro é informação fornecida pelo usuário, não foi reproduzido agora.

Referência arquitetural consultada: [NEC VR4300 User's Manual (PDF)](https://datasheets.chipdb.org/NEC/Vr-Series/Vr43xx/U10504EJ7V0UMJ1.pdf), em especial as seções de operações word/overflow (pp. 69–71, 371–374, 467–468), alinhamento e endianness (pp. 41–43, 62–65), branches/delay slots/links (pp. 77–78, 383, 393, 396, 401, 426–429) e exceções/CP0 (pp. 159, 164, 171, 174, 186, 194, 196).

## O que já está sólido

- `MipsCpuContext` representa 32 GPRs de 64 bits, HI/LO/PC, protege R0 pelos acessores e fornece offsets estáveis para o código emitido (`n64_cpu_context.hpp:15–64`).
- `ExecutableMemory` faz alocação RW, limpeza do cache e transição para RX, com limites de escrita, erros explícitos e liberação RAII (`memory_manager.cpp:12–70`).
- A emissão usa registradores temporários caller-saved e `LDRSW` para sign-extend de LW. A demonstração recompilável cobre ADDI/ADD/SW/LW/JR (`jit_compiler.cpp:54–120`, `main.cpp:38–61`).
- O build Android existente é AArch64; não apaguei nem substituí o artefato da Fase 1.

## Lacunas arquiteturais para a Fase 2

| Prioridade | Evidência no código | Impacto | Etapa indicada |
|---|---|---|---|
| Alta | `LW/SW` usam load/store nativos sem conversão endian; endereço é ponteiro-base + offset (`jit_compiler.cpp:97–120`). | A memória do N64 exigida pelo brief é big-endian; leituras/escritas de bytes e halfwords também não existem. | Definir uma camada de memória big-endian com limites e alinhamento antes de expandir acessos do JIT. |
| Alta | `ADD/ADDI/SUB` emitem aritmética word ARM e sign-extend, sem detecção de overflow (`jit_compiler.cpp:85–94`, `136–142`). | A forma signed deve gerar exceção de overflow; `ADDU/ADDIU/SUBU` precisam do mesmo resultado word sem trap. | Implementar um modelo de exceção/CP0 primeiro e compartilhar as regras entre interpretador e JIT. |
| Alta | `JR` grava PC e retorna imediatamente; nenhum branch tem delay slot (`jit_compiler.cpp:123–130`, `151–160`). | O VR4300 executa a instrução no delay slot; branch target e links dependem de PC+4/PC+8. PC também não avança para cada instrução. | Fixar semântica de PC e delay slot no interpretador antes do JIT de controle de fluxo. |
| Alta | Não há estado CP0 de Status/Cause/EPC/BadVAddr nem status de execução (`n64_cpu_context.hpp:45–50`). | Address error, overflow e reserved instruction não podem ser representados arquiteturalmente. | Expandir contexto com estado mínimo de exceção e resultado de `step`. |
| Média | Decodificação de campos está embutida no header; seleção da instrução e emissão ficam no mesmo `jit_compiler.cpp`. | Interpretador e JIT não conseguem consumir um decodificador comum validado. | Extrair `cpu/decoder.*` e `jit/arm64_emitter.*` sem alterar a memória executável validada. |
| Média | Não existe interpretador nem testes unitários/diferenciais; `main.cpp` é uma demonstração positiva de seis instruções (`main.cpp:30–67`). | Não há oráculo para validar instruções, exceções, PC ou estado de memória no JIT. | Criar interpretador de referência e testes sintéticos antes de ampliar cobertura nativa. |
| Média | Não há cache PC→bloco compilado nem invalidação em stores. | O JIT recompilaria blocos continuamente ou poderia executar código obsoleto após escrita na RAM. | Adicionar cache de blocos depois que decode/interpretador/JIT compartilhem semântica e os diferenciais estejam estáveis. |

## Conclusão da auditoria

A Fase 1 é uma demonstração funcional do caminho `MIPS subset → ARM64`, mas não é ainda um núcleo arquitetural VR4300. As maiores divergências são endianness, overflow, exceções, avanço de PC e delay slots; ampliar a lista de opcodes antes de cobrir isso espalharia comportamento incorreto pelo interpretador e pelo JIT.

Recomendação: evolução incremental, preservando esta base como referência, adicionando primeiro decoder/contexto/memória e interpretador, depois testes de borda; em seguida extrair o emissor ARM64, implementar JIT/diferenciais e por último o cache/invalidação. A etapa Android pode ser compilada aqui, mas a execução em POCO depende de um dispositivo ADB conectado.
