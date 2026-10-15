# 0002 Garras: válvula única, energizada fecha
Data: 2026-10-15. Estado: aceita (hardware definido pelo usuário).

**Contexto.** Uma única válvula eletropneumática fecha as duas garras. Com alimentação, garras fechadas; sem alimentação, abertas. Em falha, as garras devem ficar imóveis; o usuário só tem jog e leitura dos sensores.
**Decisão.**
- GPIO da válvula em nível baixo no reset (pull-down externo de 4,7 kOhm): ao ligar, as garras ficam **abertas**, o que protege o operador.
- Em falha crítica o firmware para os pulsos, mantém o driver do motor habilitado (ENA com pull-up) e **mantém a válvula como está**.
- A válvula só é energizada por `ACT_CLOSE_GRIPS` (comando de fixar) e desenergizada por `ACT_OPEN_GRIPS` (abortar a fixação ou chegada ao repouso após o retorno).
**Consequências.** Queda do 24 V, parada de emergência, reset do watchdog ou travamento do firmware **abrem as garras**: a amostra é solta e o ensaio é perdido, mas não há movimento inesperado. Aceitável para papel; revisar na análise de risco (monografia 4.4.1). Fechar as garras é risco de esmagamento de dedos: só ocorre por comando explícito. A parada de emergência também libera o motor; falta testar se o fuso se mantém parado sem energia.
**Verificar na bancada.** Tempo de abertura após perda de energia; efeito de um reset curto do watchdog sobre a pressão da garra.
