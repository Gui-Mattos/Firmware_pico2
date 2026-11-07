#ifndef PROTO_JSON_H
#define PROTO_JSON_H
/*
 * Protocolo JSON v1 entre a Pico 2 e a GUI (docs/protocolo-json-v1.md). C puro, sem Pico SDK e sem malloc.
 *
 * Recepção: cada caractere vindo da USB passa por proto_rx_char(). Uma linha que COMEÇA com '{' é do protocolo e fica
 * aqui; qualquer outra linha é devolvida ao chamador (o cal_cli continua recebendo os comandos de texto).
 * Uma linha completa vira um comando na fila (proto_peek / proto_drop). O módulo não decide nada sobre a máquina: só
 * traduz. Quem aceita ou recusa é a máquina de estados, como no CLI de bancada.
 *
 * Envio: as funções proto_fmt_* montam UMA linha JSON (sem o '\n') num buffer do chamador e devolvem o tamanho, ou um
 * valor negativo se não coube.
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "machine_fsm.h"
#include "proto_config.h"

typedef enum {
    PK_NONE = 0,
    PK_MACHINE,     /* ref, clamp, test, abort, return, ack, open, goto: vira machine_cmd_t */
    PK_JOG,         /* jog com sentido e velocidade; a GUI renova a cada 200 ms (homem-morto do sequenciador) */
    PK_JOG_STOP,    /* solta o botão de jog */
    PK_GAP,         /* abertura de ensaio em mm */
    PK_HELLO,       /* pede a identificação */
    PK_STATUS,      /* pede um "st" imediato */
    PK_HB,          /* sinal de vida da GUI */
    PK_TARE,        /* tara da célula de carga (regras em tare_guard.h) */
    PK_CAL,         /* linha do CLI de calibração (só show, cap, rate, tare, cal ...); "ts" = data/hora para o cal save */
    PK_CAL_INFO,    /* pede a mensagem "cal" (estado da calibração) */
    PK_INVALID      /* linha JSON mal formada ou comando desconhecido */
} proto_kind_t;

typedef struct {
    proto_kind_t  kind;
    uint32_t      id;          /* "id" da GUI (0 se ausente); volta no "ack" */
    machine_cmd_t mcmd;        /* PK_MACHINE e PK_JOG (CMD_JOG_POS/NEG) */
    uint32_t      speed_x100;  /* PK_JOG: mm/min x100 */
    uint32_t      gap_mm;      /* PK_GAP */
    char          line[PROTO_CAL_LINE_MAX];   /* PK_CAL */
    uint32_t      ts;          /* PK_CAL: s desde 1970 (UTC); 0 se ausente */
    const char   *name;        /* nome canônico do comando, para o "ack" (texto fixo) */
    const char   *why;         /* PK_INVALID: motivo (texto fixo) */
} proto_cmd_t;

typedef struct {
    char        buf[PROTO_LINE_MAX];
    uint16_t    len;
    uint8_t     mode;          /* início de linha, linha JSON ou linha de texto */
    bool        overflow;
    bool        after_json;    /* a linha JSON terminou em '\r': o '\n' seguinte também é dela */
    proto_cmd_t q[PROTO_QUEUE_LEN];
    uint8_t     head;
    uint8_t     count;
    bool        ever_rx;
    uint32_t    last_rx_ms;    /* última linha JSON válida recebida */
    uint32_t    lines_ok;
    uint32_t    lines_bad;
    uint32_t    dropped;       /* comandos perdidos por fila cheia */
} proto_t;

void proto_init(proto_t *p);
/* true se o caractere pertence a uma linha JSON (o chamador não deve repassá-lo ao cal_cli). */
bool proto_rx_char(proto_t *p, char ch, uint32_t now_ms);
const proto_cmd_t *proto_peek(const proto_t *p);   /* próximo comando, ou NULL */
void proto_drop(proto_t *p);                       /* retira o comando visto em proto_peek */
bool proto_link_ok(const proto_t *p, uint32_t now_ms);

/* Exposto para os testes: interpreta UMA linha (sem o '\n'). Sempre preenche *out; false = PK_INVALID. */
bool proto_parse_line(const char *line, proto_cmd_t *out);

/* ---------- mensagens enviadas ---------- */

typedef struct {
    uint32_t seq;          /* conta as amostras; um salto na GUI = linha perdida */
    uint64_t t_us;         /* carimbo da amostra (us desde o boot) */
    bool     has_force;
    float    force_n;      /* força filtrada */
    int32_t  raw;          /* leitura bruta do HX711 */
    bool     has_x;
    float    x_mm;         /* posição do carro em relação ao zero (só referenciado) */
    bool     has_d;
    float    d_mm;         /* deslocamento desde o início do ensaio (ENSAIO e CONCLUÍDO) */
} proto_sample_t;

typedef struct {
    uint32_t    ms;            /* tempo desde o boot */
    uint8_t     state;         /* machine_state_t */
    const char *phase;         /* fase do sequenciador */
    bool        moving;
    bool        referenced;
    float       gap_mm;        /* abertura atual entre as garras (só referenciado) */
    uint32_t    gap_set_mm;    /* abertura de ensaio escolhida */
    bool        grips_closed;  /* válvula energizada */
    bool        in_ref, in_lmin, in_lmax, in_estop;   /* entradas filtradas, true = acionada */
    uint32_t    faults;        /* falhas travadas (máscara SAFE_F_*) */
    uint8_t     lc_status;     /* lc_status_t */
    bool        cal_ok;
    bool        has_force;
    float       force_n;
    float       tare_n;        /* força que a tara atual desconta (0 = sem tara) */
    uint32_t    tx_dropped;    /* linhas descartadas porque o PC não lia a USB (desde o boot) */
    bool        link;
    bool        has_test_ms;
    uint32_t    test_ms;       /* tempo de ensaio (ENSAIO) */
} proto_status_t;

typedef struct {
    const char *end;           /* "ruptura" ou "curso_maximo" */
    float       fmax_n;
    float       x_fmax_mm;
    float       x_drop_mm;
    float       travel_mm;
    uint32_t    dur_ms;
    uint32_t    gap_mm;
} proto_result_t;

int proto_fmt_hello(char *b, size_t n, const char *fw, uint32_t capacity_g, uint32_t sps, uint32_t steps_per_mm);
int proto_fmt_sample(char *b, size_t n, const proto_sample_t *s);
int proto_fmt_status(char *b, size_t n, const proto_status_t *s);
int proto_fmt_ack(char *b, size_t n, uint32_t id, const char *name, bool ok, int res, const char *why);
int proto_fmt_state(char *b, size_t n, uint32_t ms, int from, int to);
int proto_fmt_fault(char *b, size_t n, uint32_t ms, const char *name, uint32_t bit);
int proto_fmt_result(char *b, size_t n, uint32_t ms, const proto_result_t *r);

typedef struct {
    uint32_t    capacity_g;
    uint32_t    sps;
    bool        valid;          /* calibração aplicada (RAM) */
    uint32_t    mass_g;         /* massa da calibração aplicada */
    int32_t     zero_raw;
    int32_t     span_raw;
    float       counts_per_kgf;
    float       tare_n;
    bool        stored;         /* há registro na flash */
    bool        unsaved;        /* calibração nova aplicada e ainda não gravada */
    uint32_t    count;          /* calibrações gravadas */
    uint32_t    ts[3];          /* datas das 3 últimas (s desde 1970), a mais recente primeiro; 0 = sem data */
    const char *busy;           /* "zero", "span" ou NULL (sem captura) */
    uint32_t    prog;           /* amostras capturadas */
    uint32_t    of;             /* amostras da captura */
    bool        mass_set;       /* 'cal mass' feito */
    uint32_t    mass_sel_g;     /* massa escolhida para a calibração em andamento */
    bool        zero_ok;        /* 'cal zero' feito */
} proto_cal_info_t;

int proto_fmt_cal(char *b, size_t n, const proto_cal_info_t *c);

const char *proto_result_why(cmd_result_t r);   /* texto curto para o "ack" */

#endif
