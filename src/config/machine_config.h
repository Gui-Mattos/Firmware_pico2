#ifndef MACHINE_CONFIG_H
#define MACHINE_CONFIG_H
/*
 * Parâmetros da máquina. Valores iniciais decididos em 15/10/2026
 * (plano de arquitetura v0.3/v0.4); tudo aqui deve ser validado na bancada (testes T-01 a T-12 da monografia).
 * Sem dependência do Pico SDK: usado pelos testes de PC.
 */

/* --- Mecânica (suposições a confirmar: polia de 16 dentes no motor, fuso de 1 entrada) --- */
#define DRV_STEPS_PER_REV     3200u   /* DM542: 16 micropassos (SW5 ON, SW6 ON, SW7 OFF, SW8 ON) */
#define MECH_RATIO_NUM        32u     /* polia do fuso (dentes) */
#define MECH_RATIO_DEN        16u     /* polia do motor (dentes) */
#define MECH_PITCH_UM         5000u   /* avanço do fuso: 5 mm/volta */
/* 3200 * 2 / 5 mm = 1280 passos/mm */
#define STEPS_PER_MM          ((DRV_STEPS_PER_REV * MECH_RATIO_NUM * 1000u) / (MECH_RATIO_DEN * MECH_PITCH_UM))

/* --- Limites do DM542 (manual v1.0) --- */
/* Manual do DM542: pulso e intervalo >= 2,5 us; usamos 5 us (margem de 2x, D21 do plano) */
#define STEP_PULSE_HIGH_US    5u
#define STEP_PULSE_LOW_MIN_US 5u
#define DRV_SETUP_DIR_US      20u     /* DIR/ENA antes do pulso (mínimo do manual: 5 us) */
#define DRV_MAX_PULSE_HZ      200000u

/* --- Ensaio --- */
#define KGF_TO_N              9.80665f
#define OVERLOAD_KGF          30.0f
#define OVERLOAD_N            (OVERLOAD_KGF * KGF_TO_N)   /* 294,2 N */
#define OVERLOAD_SAMPLES      2u      /* amostras brutas seguidas acima do limite */
#define RUPTURE_DROP_FRACTION 0.10f   /* queda de 10% abaixo do máximo */
#define RUPTURE_CONFIRM_US    2000000u /* queda mantida por 2 s (decisão do usuário, 15/10/2026) */
#define RUPTURE_MIN_FORCE_N   1.0f    /* ignora ruído com máximo ainda pequeno (proposta) */
#define JOG_MAX_MM_MIN_X100   6000u   /* 60,00 mm/min: teto do jog em FALHA */
/* Jog (usado na calibracao da celula): o operador escolhe a velocidade. O mestre precisa renovar o comando; sem renovacao
 * por JOG_TIMEOUT_MS o carro para (homem-morto). */
#define JOG_MIN_MM_MIN_X100    100u   /* 1,00 mm/min */
#define JOG_MAX_READY_MM_MIN_X100 30000u   /* 300 mm/min em PRONTO */
#define JOG_TIMEOUT_MS         500u
#define JOG_RUN_MM             500u   /* distancia planejada; o jog para antes por soltar/limite */

/* --- Célula de carga / HX711 (v0.2.0; valores a validar na bancada) --- */
/* O módulo vem com RATE fixo em 80 SPS (sem pino acessível): a taxa de saída é 80 / decimação. */
#define LC_ADC_SPS_HW            80u
#define LC_CAPACITY_DEFAULT_G    36000u   /* célula do projeto: 36 kg (decisão do usuário, 19/10/2026) */
#define LC_CAPACITY_MIN_G        1000u
#define LC_CAPACITY_MAX_G        200000u
/* Sobrecarga proporcional à capacidade: 30 kgf para 36 kg (5/6). Para 10 kg dá 8,33 kgf (usuário: 8,3 kgf). */
#define OVERLOAD_FRACTION_NUM    5u
#define OVERLOAD_FRACTION_DEN    6u
/* Tara pela GUI (comando "tare", v0.6.0): aceita só se a leitura estiver a no máximo 4% da capacidade do zero da
 * calibração (1,44 kgf = 14,1 N para 36 kg; 0,4 kgf para a célula de 10 kg da bancada). Ver app/tare_guard.h. */
#define TARE_MAX_PERCENT         4u
#define LC_TIMEOUT_US            500000u  /* sem amostra por 0,5 s: módulo ausente ou travado */
#define LC_FROZEN_SAMPLES        40u      /* 40 leituras idênticas seguidas: congelado */
/* Calibração */
#define CAL_MASS_MIN_PERCENT     10u      /* massa de referência >= 10% da capacidade */
#define CAL_CAPTURE_SAMPLES      160u     /* 2 s a 80 SPS */
#define CAL_MAX_SPREAD_COUNTS    2000     /* máx-mín dentro da captura (estabilidade) */
#define CAL_MIN_SPAN_COUNTS      10000    /* resposta mínima entre zero e massa */

/* --- Gerador de passos (v0.3.0; aceleração e partida provisórias, a medir na bancada) --- */
#define STEP_PERIOD_MIN_US         (STEP_PULSE_HIGH_US + STEP_PULSE_LOW_MIN_US)   /* 10 us: 5 alto + 5 baixo */
#define STEP_START_HZ              50u      /* frequência de partida da rampa */
#define STEP_MIN_HZ                16u      /* abaixo disso o período não cabe no acumulador (62,5 ms) */
#define STEP_ACCEL_DEFAULT_STEPS_S2 (10u * STEPS_PER_MM)   /* 10 mm/s^2 = 12800 passos/s^2 */
#define STEP_RING_SIZE             128u     /* anel de períodos (potência de 2): ~20 ms a 6,4 kHz, ~300 ms a 427 Hz */
#define STEP_PIO_OVERHEAD_US       9u       /* ciclos fixos do programa PIO (5 alto + 1 + 1 + 1 + 1); ver stepgen.pio */
#define RETURN_SPEED_MM_MIN_X100   30000u   /* retorno: 300 mm/min = 6,4 kHz */

/* --- v0.4.0: entradas e segurança (polaridades e tempos: propostas a validar na bancada) --- */
#define IN_DEBOUNCE_LIMIT_MS     5u    /* chaves NF de limite: tempo estável antes de mudar de estado */
#define IN_DEBOUNCE_REF_MS       5u    /* sensor de referência */
#define IN_DEBOUNCE_ESTOP_MS     2u    /* monitor de emergência */
/* Entradas ligadas ao GND com pull-up interno. Nível BAIXO = contato fechado. */
#define IN_REF_ACTIVE_LEVEL      0     /* botão ou sensor NPN: apertado/detectado = nível baixo */
#define IN_LIMIT_ACTIVE_LEVEL    1     /* NF: fechado (OK) = baixo; aberto ou fio rompido = alto = acionado */
#define IN_ESTOP_ACTIVE_LEVEL    1     /* NF: idem */
/* Sentido positivo (+) aumenta a força de tração? Suposição a confirmar: em sobrecarga o JOG só vai no outro sentido. */
#define DIR_POSITIVE_INCREASES_FORCE 1
/* O limite mínimo fica no lado negativo do curso e o máximo no lado positivo (suposição a confirmar). */

/* --- v0.5.0: sequenciador (valores iniciais PROPOSTOS; validar na bancada e com amostras reais) --- */
/* Referenciamento (decisão do usuário, 19/10/2026): busca no sentido + a 300 mm/min até o sensor; recua devagar
 * até soltar o sensor e mais REF_CLEAR; volta a 60 mm/min até o sensor; zera a coordenada nesse ponto. */
#define REF_SEARCH_MM_MIN_X100   30000u   /* 300 mm/min */
#define REF_SLOW_MM_MIN_X100      6000u   /* 60 mm/min */
#define REF_SEARCH_MAX_MM         500u    /* sem achar o sensor até aqui: falha */
#define REF_BACKOFF_MAX_MM         20u    /* sem soltar o sensor até aqui: falha */
#define REF_CLEAR_MM_X100         100u    /* 1,00 mm além do ponto em que o sensor soltou */
#define REF_APPROACH_MAX_MM        25u
/* Abertura entre as garras (comprimento livre da amostra), definida pelo operador. No sensor de referência a abertura é
 * REF_OPENING_MM; o sentido + do motor AUMENTA a abertura (a garra móvel puxa a amostra e a força sobe).
 * Posição de PRONTO/repouso = a posição da abertura escolhida: zero - (REF_OPENING_MM - abertura).
 * v0.6.1 (decisão do usuário, 07/11/2026): abertura no sensor 250 mm (era 300 mm). A abertura máxima de ensaio cai para
 * 210 mm: o ensaio anda até TEST_MAX_TRAVEL_MM (30 mm) no sentido que abre e não pode chegar ao sensor
 * (250 - 30 - 10 mm de margem). A abertura escolhida fica gravada na flash (cal_store) e volta ao religar. */
#define REF_OPENING_MM           250u
#define GAP_MIN_MM                40u
#define GAP_MAX_MM               210u
#define GAP_DEFAULT_MM           100u
#define GAP_SENSOR_MARGIN_MM      10u
#define SEQ_POS_TOL_STEPS          3
/* Fixação e ensaio */
#define ZERO_TOL_N                 0.5f   /* força em repouso aceita para fixar */
#define GRIPS_SETTLE_MS            500u   /* sem pressostato: tempo para as garras fecharem */
#define PRELOAD_MIN_N             -1.0f   /* faixa de pré-carga depois de fixar */
#define PRELOAD_MAX_N              2.0f
#define TEST_SPEED_MM_MIN_X100     2000u  /* 20 mm/min */
#define TEST_MAX_TRAVEL_MM         30u    /* curso máximo do ensaio; sem ruptura = resultado inválido */
_Static_assert(GAP_MAX_MM + TEST_MAX_TRAVEL_MM + GAP_SENSOR_MARGIN_MM <= REF_OPENING_MM,
               "abertura maxima + curso do ensaio passaria do sensor de referencia");
_Static_assert(GAP_MIN_MM <= GAP_DEFAULT_MM && GAP_DEFAULT_MM <= GAP_MAX_MM, "abertura padrao fora da faixa");
#define NO_SAMPLE_MM               20u    /* deslocamento com força abaixo do mínimo: amostra ausente (FALHA) */

#endif
