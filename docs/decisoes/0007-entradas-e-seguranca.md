# 0007 Entradas e segurança (v0.4.0)
Data: 2026-10-19. Decisões do usuário: propostas do plano (filtro 5 ms nos limites e na referência, 2 ms na emergência, JOG de 60 mm/min em falha); referência simulada com botão, limites com chaves NF.

- **Fio rompido é falha:** limites e emergência são NF com pull-up interno; contato aberto e fio solto leem o mesmo nível (alto = acionado). Modo seguro por construção.
- **Primeira leitura sem filtro:** evita falha falsa no boot e não perde um limite já aberto.
- **Varredura a 1 kHz em vez de IRQ** (plano original): reação <= 6 ms. A 6,4 kHz são cerca de 38 passos (0,03 mm). A emergência continua cortando a potência por hardware. Se a validação mostrar que não basta, migrar para IRQ de GPIO sem mudar `safety`.
- **Falhas travadas:** só `ack` limpa, e só se a causa sumiu. Subfluxo do gerador de passos é um evento (não tem causa persistente).
- **Sobrecarga** com amostras brutas (sem filtro), 2 seguidas, limite 5/6 da capacidade; só com célula calibrada.
- **JOG em falha:** só no sentido que libera; emergência ou os dois limites: nenhum; sobrecarga: só no sentido que reduz a força. Suposições a confirmar: positivo aumenta a força, mínimo no lado negativo (`machine_config.h`).
