#ifndef PROTO_CONFIG_H
#define PROTO_CONFIG_H
/*
 * Protocolo de telemetria e comandos em JSON (uma mensagem por linha, NDJSON) pela USB CDC.
 * Especificação: docs/protocolo-json-v1.md. A GUI ignora as linhas de texto do log; o terminal serial continua funcionando.
 * 0 = desliga o protocolo (só o log de texto e os comandos de texto).
 */
#define TRACAO_JSON_PROTOCOL     1

#define PROTO_VERSION            1u
#define PROTO_STATUS_PERIOD_MS   100u    /* mensagem "st" a 10 Hz */
#define PROTO_LINK_TIMEOUT_MS    1000u   /* sem nenhuma linha JSON da GUI por 1 s: enlace perdido (só informativo) */
#define PROTO_LINE_MAX           160u    /* maior linha aceita da GUI, com o terminador */
#define PROTO_OUT_MAX            320u    /* maior linha enviada */
#define PROTO_QUEUE_LEN          4u      /* comandos recebidos esperando o próximo ciclo */
#define PROTO_CAL_LINE_MAX       40u     /* comando "cal": linha do CLI de calibração (= CAL_CLI_LINE_MAX) */
#define PROTO_JOG_MAX_X100       100000u /* teto de sanidade da velocidade lida (1000 mm/min); a faixa real é do sequenciador */

#endif
