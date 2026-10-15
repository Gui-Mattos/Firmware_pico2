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
#define JOG_MAX_MM_MIN_X100   6000u   /* 60,00 mm/min (proposta) */

#endif
