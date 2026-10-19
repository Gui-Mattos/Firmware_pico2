# tracao-fw

Firmware do nó de tempo real (Raspberry Pi Pico 2 / RP2350) do sistema embarcado para ensaios de tração em papel e cartão
(ABNT NBR NM ISO 1924-2). TCC, Poli-USP. Plano completo: `Notes/Firmware/Firmware_plano-arquitetura_v0.4.md` no vault de documentação.

Estado: **v0.5.0**: sequenciador (referenciar, fixar, ensaiar, retornar) com garras simuladas por LED em GP18. Antes (v0.4.0): entradas (referência, limites, emergência) e segurança com falhas travadas; JOG restrito em falha. Antes (v0.3.0): gerador de pulsos de passo por PIO (anel de 128 períodos, rampa trapezoidal), comandos e medidor de pulsos de bancada (desligados por padrão). Passa nos testes de PC; os drivers novos ainda não foram compilados nem testados na bancada. Leitura da célula (v0.2.0) validada na bancada.

## Camadas (cada uma só chama a de baixo)
```
src/main.c            L5  laço principal
src/app/              L4  máquinas de estado (C puro, sem Pico SDK)
src/services/         L3  crc16, crc32, perfil de movimento, fim de ensaio, célula de carga, armazenamento da calibração (C puro, sem Pico SDK)
src/hal/              L2  interfaces (cabeçalhos)
src/drivers_pico2/    L1  implementação com o Pico SDK (única camada que conhece o chip)
src/board/            pinos;  src/config/ parâmetros da máquina
tests/                testes de PC dos serviços e da aplicação (mesmos .c do firmware)
```
**Por quê:** a lógica que decide o comportamento da máquina (L3 e L4) roda e é testada no PC, sem hardware.

## Ambiente (VS Code)
1. Extensão **Raspberry Pi Pico** (instala SDK 2.x, toolchain, Ninja, CMake e picotool). Em *Import Project*, escolha esta pasta e placa **pico2**.
2. Compilar e gravar pela extensão (BOOTSEL ao ligar o USB, ou arrastar `build/tracao_fw.uf2`). O log sai pela porta serial USB.
3. Testes de PC: precisa de gcc, cmake e ninja no PATH (Windows: MSYS2 UCRT64). `scripts/test.ps1` (Windows) ou `scripts/test.sh`.
4. Linha de comando: `scripts/build.ps1` ou `scripts/build.sh` (exigem `PICO_SDK_PATH` e `arm-none-eabi-gcc`).

## Convenções
- Versão por tags do git (`v0.1`, ..., `v1.0`, `v1.1`, `v2.0`) e `CHANGELOG.md`. A versão vai no binário (`git describe`).
- Compilação dos serviços e da aplicação com `-Wall -Wextra -Wconversion -Werror`.
- Decisões em `docs/decisoes/` (um arquivo por decisão). Rastreabilidade em `docs/rastreabilidade.md`.
- Trabalho com Claude Code: leia `CLAUDE.md`.

## Próximos passos (plano, Seção 12)
2. HX711 por PIO, filtros e calibração (feito). 3. Gerador de passos por PIO (v0.3.0, falta a bancada). 4. Entradas e segurança. 5. Sequenciador. 6. Modbus mestre. 7. Persistência, diagnóstico, watchdog. 8. Ensaios.

## Repositórios relacionados
Documentação (monografia, memorial, cronograma, vault) e software da RPi 4 (`Software_RPi4_teste`) são repositórios separados.

## Configuração do Claude Code e do VS Code (copiar uma vez)
As ferramentas remotas não podem escrever em `.claude/` nem `.vscode/`, então os modelos estão em `docs/ambiente/`. Copie assim e revise antes de usar:
```
mkdir .claude\rules, .vscode
copy docs\ambiente\claude-settings.json       .claude\settings.json
copy docs\ambiente\claude-rules-seguranca.md  .claude\rules\seguranca.md
copy docs\ambiente\vscode-extensions.json     .vscode\extensions.json
```
`.claude/settings.json` (permissões compartilhadas) deve ser versionado; `.vscode/` é ignorado, exceto `extensions.json`.
