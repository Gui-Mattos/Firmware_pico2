#ifndef CAL_CLI_H
#define CAL_CLI_H
/*
 * Comandos de texto (USB) para configurar e calibrar a célula de carga. C puro; a saída vai por hal_log.
 * Comandos: help | show | cap <valor> | rate <80|40|20|10> | tare |
 *           cal mass <valor> | cal zero | cal span | cal abort | cal save | cal erase
 * Valores levam unidade obrigatória: 500g, 2kg, 36kg, 0.5kg.
 * Calibrar, tarar, gravar e apagar só são aceitos em INIT, NAO_REF, PRONTO, CONCLUIDO e FALHA:
 * apagar um setor de flash trava o processador por dezenas de ms e não pode ocorrer em ensaio.
 */
#include <stdbool.h>
#include <stdint.h>
#include "cal_store.h"
#include "load_cell.h"
#include "machine_fsm.h"

#define CAL_CLI_LINE_MAX 40u

typedef enum { CLI_CAP_NONE = 0, CLI_CAP_ZERO, CLI_CAP_SPAN } cli_capture_kind_t;

typedef struct {
    load_cell_t *lc;
    cal_store_t *store;
    machine_state_t state;
    char     line[CAL_CLI_LINE_MAX];
    uint8_t  len;
    bool     overflow;
    /* processo de calibração */
    uint32_t mass_g;
    bool     mass_set;
    bool     zero_done;
    int32_t  zero_raw;
    cli_capture_kind_t kind;
    lc_capture_t cap;
    /* gancho para comandos extras (bancada): recebe os tokens; devolve true se tratou */
    bool (*ext_fn)(void *ctx, int argc, char **argv);
    void *ext_ctx;
} cal_cli_t;

void cal_cli_init(cal_cli_t *c, load_cell_t *lc, cal_store_t *store);
void cal_cli_set_state(cal_cli_t *c, machine_state_t s);
void cal_cli_set_ext(cal_cli_t *c, bool (*fn)(void *, int, char **), void *ctx);
void cal_cli_char(cal_cli_t *c, char ch);          /* alimentar com cada caractere recebido */
void cal_cli_on_raw(cal_cli_t *c, int32_t raw);    /* cada amostra bruta, para a captura em andamento */
void cal_cli_tick(cal_cli_t *c);                   /* a cada ciclo: aborta a captura se o módulo sumiu */

/* Cola de inicialização */
void cal_cli_data_from_lc(const load_cell_t *lc, cal_data_t *d);
void cal_cli_apply_data(load_cell_t *lc, const cal_data_t *d);   /* valida e aplica; valores ruins viram o padrão */

#endif
