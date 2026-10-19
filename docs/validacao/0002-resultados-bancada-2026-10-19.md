# Validação de bancada 0002: resultados do gerador de passos (v0.3.0)
Data: 2026-10-19. Firmware v0.3.0 (banner ainda "v0.2.0-dirty", sem tag), `TRACAO_BENCH_COMMANDS 1`, Pico 2 sem motor nem DM542, medidor interno de pulsos no GP10. Aceleração 12800 passos/s2 (10 mm/s2), partida a 50 Hz.

| Comando | Passos (IRQ) | Medidor | Largura em alto | Período médio (CPU) | Período mín. (hardware) |
|---|---:|---:|---|---:|---:|
| `mov 2000 400hz` | 2000 | 1999 | 4,92 us (máx. 4,96) | 2507,2 us | 2499,8 us (esperado 2500) |
| `mov 20000 20mm/min` | 20000 | 19999 | 4,92 us | **2344,6 us** (esperado 2343,75; +0,035%) | 2342,8 us |
| `mov 64000 6400hz` | 64000 | 63999 | 4,92 us | 163,8 us (inclui as rampas) | 155,8 us (esperado 156,25) |
| `mov 64000 6400hz` + `stop` | 18403 | 18403 | 4,92 us | - | - |
| `mov -1000 400hz` | 1000 | - | - | - | - |

**Conclusões.**
- Posição: 104403 passos após os 4 movimentos (2000 + 20000 + 64000 + 18403 = 104403) e 103403 após `mov -1000`: sentido negativo conta para baixo, a conta fecha exatamente.
- Velocidade de ensaio (T-04): 20 mm/min dá 426,5 Hz, erro de +0,035% no período médio, incluindo as rampas. Limite do requisito é ±25%.
- 6,4 kHz (retorno 300 mm/min): sem subfluxo, sem perda de passo. Tempo total 10,48 s, coerente com 9,5 s de cruzeiro mais duas rampas de 0,5 s.
- Largura do pulso: 4,92 us medida; o valor real é 5 us (o medidor tem viés de ~-0,08 us por entrar na contagem alguns ciclos depois da subida). Dentro de 5 us +-0,4.
- Medidor mostra 1 pulso a menos que a IRQ: ele só fecha o pulso na subida do seguinte, então perde o último. Antes da correção o `meter` marcava "DIFERENTE" por isso; agora compara com a contagem da IRQ (tolerância 1), e os dois contadores são independentes.
- `stop` no meio do movimento: STEP vai a baixo, movimento fica "interrompido", sem passos extras depois.
- O "período máx. 19999,9 us" é o primeiro intervalo da rampa (partida a 50 Hz), não jitter. O jitter no cruzeiro não aparece nesses números; só se sabe que o mínimo ficou a 0,45 us do valor ideal (156,25).

**Pendente.** ENA (D24), sentido físico do DIR (nível de GP11 por multímetro), motor ligado sem carga, jitter no cruzeiro.
