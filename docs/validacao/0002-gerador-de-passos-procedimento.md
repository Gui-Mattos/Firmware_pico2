# Validação de bancada 0002: gerador de passos (v0.3.0) - PROCEDIMENTO (resultados: pendentes)
**Antes de tudo:** motor DESCONECTADO do DM542 em todos os testes abaixo. Compile com `TRACAO_BENCH_COMMANDS 1` (`src/config/bench_config.h`) e volte para 0 depois.

1. **Medidor interno.** Os comandos funcionam sem ligar nada: o medidor lê o pino GP10 internamente.
   - `mov 2000 400hz` e depois `meter`. Esperado: 1999 ou 2000 pulsos (o medidor só fecha um pulso na subida do seguinte e perde o último), largura 5 us +-0,4, "contagem OK", "largura OK", período médio ≈ 2500 us (a rampa inclui aceleração; use um movimento longo, `mov 20000 400hz`, para a média ficar perto de 2500).
   - `mov 20000 20mm/min` (426,67 Hz): média do período perto de 2343,75 us (T-04: 20 ± 5 mm/min).
2. **Alta frequência.** `mov 64000 6400hz` e `meter`: largura 5 us, nenhuma perda (contagem OK), jitter (max - min do período) de poucos centenas de ns. Repita com `mov 64000 300mm/min`.
3. **Subfluxo.** Não é induzido; se aparecer "FALHA: faltou periodo", registre a velocidade e o que mais estava ocorrendo (por exemplo `cal save`, que é bloqueado durante o movimento).
4. **Parada imediata.** `mov 64000 6400hz`, `stop` no meio, `pos`: o movimento termina, `meter` mostra pulsos < planejados, STEP volta a baixo.
5. **Sentido.** `mov -1000 400hz` e `pos` mostram posição decrescente. Conferir fisicamente o nível de DIR (GP11) com multímetro: `DRV_DIR_FORWARD_LEVEL` em `board_pins.h` define o nível do sentido +.
6. **ENA (D24).** Teste de polaridade do ENA do DM542 ainda pendente: só depois, e com o motor sem carga, ligar o motor.

Registrar os valores impressos de `meter` e a data, como em `0001`.
