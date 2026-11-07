#ifndef CAL_CLI_H
#define CAL_CLI_H
/*
 * Comandos de texto (USB) para configurar e calibrar a célula de carga. C puro; a saída vai por hal_log.
 * Comandos: help | show | cap <valor> | rate <80|40|20|10> | tare |
 *           cal mass <valor> | cal zero | cal span | cal abort | cal save | cal erase
 * Também pela GUI (JSON "cal", v0.6.2): cal_cli_exec() com a mesma linha. O 'cal save' depois de uma calibração nova
 * soma 1 ao contador de calibrações na flash e grava a data/hora recebida da GUI (cal_cli_set_save_time).
 * Valores levam unidade obrigatória: 500g, 2kg, 36kg, 0.5kg.
 * Calibrar, tarar, gravar e apagar só são aceitos em INIT, NAO_REF, PRONTO, CONCLUIDO e FALHA:
 * apagar um setor de flash trava o processador por dezenas de ms e não pode ocorrer em ensaio.
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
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
    bool     cal_new;      /* zero e span novos aplicados e ainda não gravados: o próximo 'cal save' conta +1 */
    uint32_t save_ts;      /* data/hora (s desde 1970) enviada pela GUI para o próximo 'cal save'; 0 = sem data */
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

/* Comandos que a GUI pode mandar (JSON "cal"): só os de configuração e calibração da célula, nunca os de bancada.
 * Inline para o proto_json usar sem depender do resto do CLI. */
static inline bool cal_cli_line_allowed(const char *line)
{
    static const char *const ok[] = { "show", "cap", "rate", "tare", "cal" };
    while (*line == ' ') {
        line++;
    }
    for (size_t i = 0u; i < sizeof ok / sizeof ok[0]; i++) {
        const size_t n = strlen(ok[i]);
        if (strncmp(line, ok[i], n) == 0 && (line[n] == '\0' || line[n] == ' ')) {
            return true;
        }
    }
    return false;
}
/* Executa uma linha completa (como se viesse do terminal). false se não for um comando permitido (nada é feito). */
bool cal_cli_exec(cal_cli_t *c, const char *line);
/* Data/hora (s desde 1970, UTC) a gravar no próximo 'cal save'. A Pico não tem relógio: quem sabe a hora é a GUI. */
void cal_cli_set_save_time(cal_cli_t *c, uint32_t unix_s);

/* Cola de inicialização */
void cal_cli_data_from_lc(const load_cell_t *lc, cal_data_t *d);
/* Estados em que a flash pode ser apagada/gravada (sem ensaio). Com o carro andando também não: ver main.c. */
bool cal_cli_flash_allowed(machine_state_t s);
void cal_cli_apply_data(load_cell_t *lc, const cal_data_t *d);   /* valida e aplica; valores ruins viram o padrão */

#endif
