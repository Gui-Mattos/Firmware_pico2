# 0004 - Sequenciador: procedimento de bancada (v0.5.0)

Pré-requisitos: firmware com `TRACAO_BENCH_COMMANDS 1`; entradas como em 0003 (botão = referência GP14, NF limites GP15/GP16, emergência GP17); LED em GP18 (pino 24) -> 330 ohm -> LED -> GND; motor ligado e livre para andar; célula de carga conectada e calibrada.
Abertura de ensaio: `gap` mostra o valor (padrão 100 mm); `gap 100` define. `gap N` só guarda o valor; `goto` leva o carro à abertura (sem nova referência); `ref` e `return` também vão para ela. `clamp` e `test` só são aceitos com o carro parado na abertura escolhida (`st` mostra "na abertura de ensaio" ou "FORA"). Teste extra: `gap 60`, depois `clamp` (recusado, fora da abertura), `goto` (carro anda), `abort` no meio (para), `clamp` (ainda recusado), `goto` até o fim, `clamp` (aceito). Confira com régua que a abertura entre garras confere com o valor de `gap`.
Todos os testes começam com `st` e `in` para conferir o estado.

1. **Referência sem sensor acionado**: `ref`. Esperado: estado 2, motor anda no sentido +; segure o botão da referência: o motor para, recua devagar, o botão é solto por você, o motor afasta 1 mm e volta; ao apertar de novo o motor para; estado 3. `st` mostra "referenciado" e posição 0,000 mm. (Na bancada, você faz o papel do sensor: aperte para "entrar" na zona e solte quando o motor recuar.)
2. **Repetibilidade**: repita `ref` 5 vezes sem mexer. Anote `pos` bruto ao final: a diferença deve ser <= 2 passos.
3. **Referência com o botão já apertado**: aperte e segure, `ref`: deve só recuar, e depois proceder como no teste 1.
4. **Falha sem sensor**: `ref` sem apertar nada; espere o motor andar ate 500 mm (ou use um limite): estado 8 com "sensor nao encontrado" (ou falha de limite). `ack` -> estado 1 se a causa sumiu.
5. **Abortar a referência**: `ref`, depois `abort`: motor para, estado 1.
6. **Fixar**: em estado 3, `clamp`: LED GP18 acende, estado 4. Com força fora de +-0,5 N antes do comando: recusado (estado 3, LED apagado).
7. **Ensaio antes de 500 ms**: `clamp` e `test` rapidamente: recusado; depois de 0,5 s e pré-carga entre -1 e +2 N, `test` é aceito (estado 5) e o motor anda a 20 mm/min.
8. **Ruptura simulada**: durante o ensaio, aplique força à mão (ou deixe a célula livre e puxe levemente) e depois alivie: com força caindo abaixo de 90 % do máximo por 2 s: estado 6 e log `ENSAIO CONCLUIDO` com Fmax e posições.
9. **Retorno**: `return`: estado 7, motor volta à posição de pronto (a da abertura de `gap`); ao chegar, LED apaga e estado 3.
10. **Abortar o ensaio**: `clamp`, `test`, `abort`: motor para, vai a retorno (estado 7) e termina em 3 com LED apagado. `abort` durante o retorno (estado 7) **não interrompe**: o carro chega à abertura, abre as garras (LED apaga) e o estado vai a 3. Para parar o motor no meio do retorno, use a emergência.
11. **Amostra ausente**: `clamp`, `test` sem puxar nada: depois de 20 mm (60 s): FALHA "amostra ausente", LED continua aceso, motor parado. `ack` -> estado 1.
12. **Emergência durante o ensaio**: abra a chave de emergência: motor para na hora, LED continua como estava.

Critérios: nenhum movimento depois de uma falha; o LED só muda por comando; a posição relativa ao zero em `st` coerente com o deslocamento real (régua).

14. **Voltar sem referenciar**: depois de outra amostra ausente e `ack` (estado 1), `return` leva o carro à abertura de ensaio, abre as garras (LED apaga) e vai ao estado 3 sem `ref`. Com a referência nunca feita (logo após ligar), `return` é recusado.
13. **Recuperar depois de falha** (v0.5.2): depois da amostra ausente e do `ack` (estado 1) com o LED aceso: `ref` deve ser recusado; `open` apaga o LED; `ref` então referencia e leva o carro à abertura de ensaio (estado 3).

15. **Jog** (v0.5.1; carro em PRONTO, curso livre dos dois lados): `jog - 60mm/min`: o carro anda no sentido negativo e continua até `jog 0` ou `stop`. `jog + 120mm/min`: inverte o sentido. Confira com `pos` que a abertura muda no sentido esperado. `jog + 400mm/min` e `jog + 0.5mm/min` devem ser recusados ("jog recusado (velocidade fora da faixa)"). Durante o jog, `ref`, `clamp` e `goto` são recusados. Depois de `jog 0`, `clamp` é recusado (fora da abertura); `goto` volta. Abra um limite NF durante o jog: falha de limite, carro parado; em FALHA, `jog + 30mm/min` no sentido que libera funciona e `jog - ...` em direção ao limite é recusado; `jog + 100mm/min` em FALHA é recusado (teto 60).
