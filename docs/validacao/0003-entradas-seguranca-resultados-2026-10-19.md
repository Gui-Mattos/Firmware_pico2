# Validação de bancada 0003: resultados de entradas e segurança (v0.4.0)
Data: 2026-10-19. Firmware v0.4.0 com `TRACAO_BENCH_COMMANDS 1`, Pico 2, motor ligado sem carga, referência por botão, limites por chaves NF, emergência por jumper em GP17.

Resultado informado pelo usuário: **os 12 testes do procedimento 0003 passaram** (boot normal, referência, limite máximo e mínimo parados, bloqueio de direção e JOG a 60 mm/min em falha, os dois limites abertos, limite durante o movimento, emergência, fio rompido, boot com limite aberto, sobrecarga com `cap 3kg` e 3 kgf, e a medida de reação).

**Não registrado:** os valores medidos (em especial os passos percorridos depois de abrir o limite a 6,4 kHz, teste 12, esperado < 136) e se o sentido + aumenta a força (suposição `DIR_POSITIVE_INCREASES_FORCE`). Anexar o log quando disponível.

**Pendentes:** polaridade do ENA (D24); sentido físico de DIR; confirmar a posição dos limites na máquina real.
