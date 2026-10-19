#ifndef BENCH_CONFIG_H
#define BENCH_CONFIG_H
/*
 * Comandos de bancada (mov, stop, pos, meter): movem o motor e ligam o medidor de pulsos no pino STEP.
 * 0 = firmware de produção (sem esses comandos). Mude para 1 SÓ para ensaios de bancada, sem o motor ligado
 * ao DM542 no primeiro teste.
 */
#define TRACAO_BENCH_COMMANDS 1

#endif
