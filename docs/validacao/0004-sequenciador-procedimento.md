# 0004 - Sequenciador: procedimento de bancada (v0.5.0)

Pré-requisitos: firmware com `TRACAO_BENCH_COMMANDS 1`; entradas como em 0003 (botão = referência GP14, NF limites GP15/GP16, emergência GP17); LED em GP18 (pino 24) -> 330 ohm -> LED -> GND; motor ligado e livre para andar; célula de carga conectada e calibrada.
Todos os testes começam com `st` e `in` para conferir o estado.

1. **Referência sem sensor acionado**: `ref`. Esperado: estado 2, motor anda no sentido +; segure o botão da referência: o motor para, recua devagar, o botão é solto por você, o motor afasta 1 mm e volta; ao apertar de novo o motor para; estado 3. `st` mostra "referenciado" e posição 0,000 mm. (Na bancada, você faz o papel do sensor: aperte para "entrar" na zona e solte quando o motor recuar.)
2. **Repetibilidade**: repita `ref` 5 vezes sem mexer. Anote `pos` bruto ao final: a diferença deve ser <= 2 passos.
3. **Referência com o botão já apertado**: aperte e segure, `ref`: deve só recuar, e depois proceder como no teste 1.
4. **Falha sem sensor**: `ref` sem apertar nada; espere o motor andar ate 500 mm (ou use um limite): estado 8 com "sensor nao encontrado" (ou falha de limite). `ack` -> estado 1 se a causa sumiu.
5. **Abortar a referência**: `ref`, depois `abort`: motor para, estado 1.
6. **Fixar**: em estado 3, `clamp`: LED GP18 acende, estado 4. Com força fora de +-0,5 N antes do comando: recusado (estado 3, LED apagado).
7. **Ensaio antes de 500 ms**: `clamp` e `test` rapidamente: recusado; depois de 0,5 s e pré-carga entre -1 e +2 N, `test` é aceito (estado 5) e o motor anda a 20 mm/min.
8. **Ruptura simulada**: durante o ensaio, aplique força à mão (ou deixe a célula livre e puxe levemente) e depois alivie: com força caindo abaixo de 90 % do máximo por 2 s: estado 6 e log `ENSAIO CONCLUIDO` com Fmax e posições.
9. **Retorno**: `return`: estado 7, motor volta ao zero + posição de pronto (0 por enquanto); ao chegar, LED apaga e estado 3.
10. **Abortar o ensaio**: `clamp`, `test`, `abort`: motor para, vai a retorno (estado 7) e termina em 3 com LED apagado. Abortar o retorno (`abort` em estado 7): estado 3 e LED **continua** como estava.
11. **Amostra ausente**: `clamp`, `test` sem puxar nada: depois de 20 mm (60 s): FALHA "amostra ausente", LED continua aceso, motor parado. `ack` -> estado 1.
12. **Emergência durante o ensaio**: abra a chave de emergência: motor para na hora, LED continua como estava.

Critérios: nenhum movimento depois de uma falha; o LED só muda por comando; a posição relativa ao zero em `st` coerente com o deslocamento real (régua).
