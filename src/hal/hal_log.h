#ifndef HAL_LOG_H
#define HAL_LOG_H
#include <stdbool.h>
#include <stdint.h>
void hal_log_init(void);
/* Espera até timeout_ms que um terminal abra a porta serial USB; devolve true se conectou. */
bool hal_log_wait_connection(uint32_t timeout_ms);
void hal_log(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
/* Próximo caractere recebido pela USB, sem bloquear; -1 se não há nenhum. */
int hal_log_getchar(void);
#endif
