# tracao-fw: firmware do nó de tempo real (Raspberry Pi Pico 2 / RP2350)
Máquina de ensaio de tração para papel e cartão (ABNT NBR NM ISO 1924-2). TCC Poli-USP.
Plano de arquitetura: Notes/Firmware/Firmware_plano-arquitetura_v0.4.md (vault de documentação, outro repositório).
Responda em português do Brasil. O usuário não é nativo em inglês: explique termos técnicos.

## Arquitetura (não violar)
- Camadas: app -> services -> hal (interfaces) -> drivers_pico2 -> Pico SDK.
- `src/app` e `src/services` NÃO incluem cabeçalhos do Pico SDK. Só `src/drivers_pico2` e `src/main.c`.
- C11, sem malloc depois da inicialização, sem bloqueio no laço principal, sem espera maior que 1 ms.
- Sem RTOS. Núcleo 0 faz tudo. HX711 e passos do motor por PIO.
- Estados e comandos (`machine_fsm.h`) têm os mesmos valores dos códigos Modbus aprovados. Não renumerar.

## Hardware (decisões do usuário)
- Garras: UMA válvula; energizada = fechadas, sem energia = abertas. Em falha crítica: parar pulsos, manter o driver habilitado, NÃO mexer na válvula. Usuário só tem jog restrito e leitura de sensores.
- DM542: ENA ativo em alto (pull-up externo); 3200 passos/volta (16 micropassos); pulso de 5 us; DIR/ENA 20 us antes.
- Pico 2 é stepping A2 (errata RP2350-E9): pull-down interno não funciona. Entradas com pull-up interno ou pull-down externo de 8,2 kOhm ou menos.
- HX711 em 3,3 V, 80 SPS. A taxa real é só típica: usar o carimbo de tempo de cada amostra.
- Ruptura: força <= 90% do máximo mantida por 2 s contínuos. Sobrecarga: 30 kgf (294,2 N), 2 amostras brutas seguidas.

## Regras de trabalho
- Mudança em segurança, pinos, polaridade, limites ou temporização: plano primeiro (/plan) e revisão humana.
- Teste de PC antes ou junto com o código. Nunca diga que "funciona na máquina": só que passou nos testes de PC. A bancada é do usuário.
- Cite a seção do datasheet (RP2350, DM542, HX711) ao decidir sobre hardware.
- Commits pequenos; atualizar `CHANGELOG.md` a cada tag. Nunca fazer push.

## Comandos
- Testes de PC: `scripts/test.sh` (ou `scripts/test.ps1` no Windows). Com sanitizers: `scripts/test.sh sanitize`.
- Firmware: `scripts/build.sh` ou botão Compile da extensão Raspberry Pi Pico.

## Convenções
- Nomes: `modulo_funcao()`, tipos `_t`, constantes MAIÚSCULAS. Unidades no nome: `force_n`, `pos_um`, `period_us`.
- Serviços e aplicação compilam com `-Wall -Wextra -Wconversion -Werror`.
