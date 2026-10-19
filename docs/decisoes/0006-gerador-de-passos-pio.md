# 0006 Gerador de passos por PIO (v0.3.0)
Data: 2026-10-19. Decididas pelo usuário: anel de 128 períodos com IRQ; aceleração 10 mm/s2 com partida a 50 Hz; comandos de bancada atrás de opção de compilação (desligada); sem analisador lógico nem osciloscópio, então autoteste por medidor de pulsos.

**Estrutura.** `step_gen` calcula o período de cada passo em forma fechada (sem estado acumulado que desvie), o tick de 1 ms abastece o anel e a PIO1 só lê períodos e gera pulsos. A CPU nunca gera pulso. Cada palavra da PIO é (período - 9 us); 9 us é o custo fixo das instruções do programa (`STEP_PIO_OVERHEAD_US`).

**Por que anel + IRQ e não DMA.** A IRQ "fim de passo" já é necessária para contar a posição. A FIFO de 8 posições dá 8 passos de folga e o anel de 128 dá mais ~128 passos: a 6,4 kHz isso é ~20 ms de tolerância ao laço principal; a 427 Hz (20 mm/min), ~300 ms. O tick de 1 ms nunca espera mais de 1 ms, então há folga grande.

**Falha segura.** Se faltar período com passos pendentes (TXSTALL), `stepper_ctl` para na hora e marca subfluxo; o motor nunca "continua sem comando". Parada imediata: desabilita a SM, força STEP baixo, limpa FIFO e anel, mantém ENA. Incerteza de +-1 passo na posição.

**Flash e movimento.** Apagar setor trava o processador por dezenas de ms; por isso a CLI de calibração é bloqueada durante o movimento (vê ST_TEST).

**Bancada.** `TRACAO_BENCH_COMMANDS` (padrão 0). Limite de 6400 Hz (plano original: 2 kHz; o T-04 precisa chegar a 6,4 kHz do retorno). O medidor (PIO0 SM1) só existe nessa compilação, resolução 40 ns, e não altera o pino STEP.

**Limites conhecidos.** O sinal de IRQ da PIO é um bit: com período mínimo de 10 us e atendimento de poucos us não se perde passo, mas só o medidor prova isso no hardware. O medidor mede largura e jitter por hardware; a média do período vem de instantes da CPU.
