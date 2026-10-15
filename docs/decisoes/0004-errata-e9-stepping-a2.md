# 0004 Errata RP2350-E9 (stepping A2)
Data: 2026-10-15. Estado: aceita.

**Contexto.** A Pico 2 do projeto é stepping A2. Com a entrada habilitada e o pino na região indefinida, o pull-down interno não puxa o pino para baixo (vazamento de ~120 uA mantém ~2,2 V). Pull-up interno funciona; fonte baixa impedância de 8,2 kOhm ou menos também.
**Decisão.** Entradas usam pull-up interno. Onde o repouso precisa ser nível baixo (gate dos MOSFETs de STEP e DIR, válvula), usar resistor externo de 4,7 kOhm. ENA usa pull-up externo (o driver fica habilitado no reset). Pinos não usados: não inicializar.
**Consequências.** O firmware informa a revisão do chip no boot e avisa quando é <= 2 (`chip_has_errata_e9`). Conferir no datasheet (SYSINFO CHIP_ID) a relação entre revisão e stepping.
