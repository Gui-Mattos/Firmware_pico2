# 0005 HX711, capacidade variável, calibração e armazenamento
Data: 2026-10-19. Estado: aceita (a validar na bancada).

**Contexto.** O módulo XFW-HX711 do projeto não tem o pino RATE acessível e vem fixo em 80 SPS. O aparelho final pode usar células de capacidades diferentes (bancada: 10 kg; projeto: 36 kg).
**Decisão.**
- Ligação: SCK = GP6 (pino 9), DT = GP7 (pino 10), VCC no 3V3(OUT) (pino 36), GND no pino 38. Nunca 5 V no módulo: o DT entraria a 5 V num pino de 3,3 V.
- Leitura por PIO0 SM0, canal A, ganho 128 (25 pulsos). SCK nunca fica alto durante espera (evita o power-down do HX711, SCK alto por mais de 60 us). DOUT com pull-up interno (funciona na errata E9): módulo ausente = sem amostras = `LC_TIMEOUT`.
- "Taxa variável" = decimação por média de N medianas (80, 40, 20 ou 10 SPS). A taxa de hardware continua 80 SPS. Padrão: 80 SPS.
- Capacidade da célula configurável (1 a 200 kg), padrão 36 kg. A massa de calibração é escolhida ANTES (`cal mass`, 10% a 100% da capacidade).
- Sobrecarga proporcional à capacidade: 5/6 (30 kgf para 36 kg; 8,33 kgf para 10 kg, decisão do usuário: 8,3 kgf). Ainda NÃO está ligada à máquina de estados (próximos passos).
- Calibração de dois pontos (zero e massa), cada ponto por captura de 160 amostras (2 s) com recusa se instável (variação > 2000 contagens), saturada, sem resposta (< 10000 contagens) ou invertida.
- Persistência: 2 setores de 4 KB no fim da flash, gravação no setor mais antigo, contador e CRC-32, conferência por leitura de volta. Queda de energia no meio da gravação deixa o registro anterior válido.
- Apagar/gravar flash só em INIT, NAO_REF, PRONTO, CONCLUIDO e FALHA (o processador trava dezenas de ms durante a apagada).
**Consequências.** Limiares (2000, 10000, 40 amostras congeladas, 0,5 s de timeout) são propostas a validar na bancada. A tara não é guardada na flash. Sem calibração válida não há força em N, então a sobrecarga em N exige calibração.
