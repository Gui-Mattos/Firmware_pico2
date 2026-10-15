# 0003 Critério de ruptura
Data: 2026-10-15. Estado: aceita (valores iniciais). Validação: T-03 (filtros), T-10 (repetitividade) e T-11 (comparação com a referência); a monografia não tem um teste específico de detecção de ruptura, então propõe-se acrescentar um.

**Decisão do usuário.** Ruptura = força abaixo de 90% do máximo medido, **mantida por 2 s contínuos**.
**Implementação.** `test_end.c`: o máximo é atualizado a cada amostra; qualquer amostra acima do limiar (ou novo máximo) zera a contagem; só vale se o máximo passou de 1 N (proposta, ruído). O deslocamento na ruptura usa o instante em que a queda **começou** (`rupture_drop_start_us`), não o da confirmação.
**Riscos.** Uma queda de 10% sustentada por 2 s antes do pico real (deslizamento na garra, papel com várias fases) encerra o ensaio cedo; o motor continua a 20 mm/min por 2 s após a ruptura real (0,67 mm), o que é inofensivo. Os dados brutos são gravados de qualquer forma.
