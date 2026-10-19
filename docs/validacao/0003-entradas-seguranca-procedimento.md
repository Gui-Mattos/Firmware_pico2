# Validação de bancada 0003: entradas e segurança (v0.4.0) - PROCEDIMENTO (resultados: pendentes)
Compile com `TRACAO_BENCH_COMMANDS 1`. Motor pode estar ligado, sem carga.

**Ligação (tudo entre o pino e o GND, pull-up interno; opcional 1 kΩ em série):** referência GP14 (pino 19) com botão NA; limite mínimo GP15 (pino 20) e máximo GP16 (pino 21) com chaves NF; emergência GP17 (pino 22) com contato NF ou fio até o GND (pino 23). GND nos pinos 18 e 23.

1. **Boot normal:** tudo fechado. O log não pode mostrar "FALHA"; o estado fica em 1 (NAO_REF). `in` mostra tudo 0.
2. **Referência:** aperte o botão e rode `in`: referência 1; solte: 0.
3. **Limite máximo:** durante `mov 64000 400hz`, abra a chave do limite máximo. Esperado: "FALHA: limite maximo", motor para em até ~6 ms, "estado 1 -> 8". `in` mostra o limite 1 e a falha travada. Feche a chave: a falha continua travada.
4. **Bloqueio de direção:** em FALHA (estado 8), `mov 100 400hz` (sentido +) deve ser recusado e `mov -100 60mm/min` aceito; `mov -100 2000hz` recusado (acima de 60 mm/min).
5. **Reconhecimento:** com a chave ainda aberta, `ack` deve recusar ("a causa ainda esta presente"); feche a chave e `ack`: "falha reconhecida", estado 8 -> 1.
6. **Repita 3 a 5 com o limite mínimo** (sentido do JOG oposto) e com os dois abertos (nenhum JOG).
7. **Emergência:** abra o contato/jumper do GP17: FALHA em até ~3 ms, nenhum `mov` aceito, mesmo depois de fechar até o `ack`.
8. **Fio rompido:** desconecte um fio de limite com o motor parado: FALHA (o pull-up vê "aberto").
9. **Boot com limite aberto:** abra um limite, reinicie: FALHA logo no início do log.
10. **Sobrecarga:** com a célula calibrada, pendure ou pressione acima de 8,33 kgf (célula de 10 kg): "FALHA: sobrecarga da celula" e o motor para. Só `mov` no sentido que reduz a força é aceito.
11. **Medida do tempo de reação (sem osciloscópio):** `mov 640000 6400hz`, abra o limite no meio e compare "passos feitos" do aviso de término com a posição; a diferença mostra quantos passos passaram depois da abertura (esperado menos de 40 passos a 6,4 kHz).

Registrar resultados em `0003-entradas-seguranca-resultados-AAAA-MM-DD.md`.
