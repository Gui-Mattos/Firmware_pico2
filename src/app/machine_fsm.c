#include "machine_fsm.h"

_Static_assert(ST_FAULT == 8, "estados devem coincidir com os códigos Modbus");
_Static_assert(CMD_ACK == 8, "comandos devem coincidir com os códigos Modbus");

bool machine_jog_allowed(machine_state_t s)
{
    return s == ST_READY || s == ST_FAULT;
}

static machine_out_t out(machine_state_t s, uint32_t actions, cmd_result_t r)
{
    machine_out_t o = { s, actions, r };
    return o;
}

machine_out_t machine_step(machine_state_t s, const machine_inputs_t *in)
{
    const machine_cmd_t cmd = in->cmd;
    const bool has_cmd = (cmd != CMD_NONE);
    const cmd_result_t rej = has_cmd ? RES_REJECTED_STATE : RES_ACCEPTED;

    /* 1. Falha crítica: tem prioridade sobre tudo. Para os pulsos e NÃO mexe nas garras (decisão do usuário). */
    if (in->critical_fault && s != ST_FAULT) {
        return out(ST_FAULT, ACT_STOP_PULSES, rej);
    }

    /* 2. Jog: aceito em PRONTO e FALHA; a execução é restrita fora daqui. */
    if (cmd == CMD_JOG_POS || cmd == CMD_JOG_NEG) {
        return out(s, ACT_NONE, machine_jog_allowed(s) ? RES_ACCEPTED : RES_REJECTED_STATE);
    }

    /* 3. Abortar tem prioridade sobre os demais comandos e é sempre aceito (idempotente). */
    if (cmd == CMD_ABORT) {
        switch (s) {
        case ST_REFERENCING: return out(ST_NOT_REF, ACT_STOP_PULSES, RES_ACCEPTED);
        case ST_CLAMPING:    return out(ST_READY, ACT_OPEN_GRIPS, RES_ACCEPTED);
        case ST_TEST:        return out(ST_RETURN, ACT_STOP_PULSES | ACT_START_RETURN, RES_ACCEPTED);
        /* Decisão do usuário (15/10/2026): abortar o retorno só PARA o motor e vai a PRONTO.
         * Não aciona a válvula: as garras ficam como estão (diferente da chegada normal ao repouso). */
        case ST_RETURN:      return out(ST_READY, ACT_STOP_PULSES, RES_ACCEPTED);
        default:             return out(s, ACT_NONE, RES_ACCEPTED);
        }
    }

    switch (s) {
    case ST_INIT:
        return out(in->selftest_ok ? ST_NOT_REF : ST_FAULT, in->selftest_ok ? ACT_NONE : ACT_STOP_PULSES, rej);

    case ST_NOT_REF:
        if (cmd == CMD_REF && in->limits_ok) {
            return out(ST_REFERENCING, ACT_START_REF, RES_ACCEPTED);
        }
        return out(s, ACT_NONE, rej);

    case ST_REFERENCING:
        if (in->ref_failed) {
            return out(ST_FAULT, ACT_STOP_PULSES, rej);
        }
        if (in->ref_done) {
            return out(ST_READY, ACT_NONE, rej);
        }
        return out(s, ACT_NONE, rej);

    case ST_READY:
        if (cmd == CMD_REF && in->limits_ok) {
            return out(ST_REFERENCING, ACT_START_REF, RES_ACCEPTED);
        }
        if (cmd == CMD_CLAMP && in->sample_id_ok && in->zero_ok) {
            return out(ST_CLAMPING, ACT_CLOSE_GRIPS, RES_ACCEPTED);
        }
        return out(s, ACT_NONE, rej);

    case ST_CLAMPING:
        if (cmd == CMD_TEST && in->grips_closed && in->preload_ok) {
            return out(ST_TEST, ACT_START_TEST, RES_ACCEPTED);
        }
        return out(s, ACT_NONE, rej);

    case ST_TEST:
        if (in->end == END_RUPTURE || in->end == END_MAX_TRAVEL) {
            return out(ST_DONE, ACT_STOP_PULSES, rej);
        }
        return out(s, ACT_NONE, rej);

    case ST_DONE:
        if (cmd == CMD_RETURN) {
            return out(ST_RETURN, ACT_START_RETURN, RES_ACCEPTED);
        }
        return out(s, ACT_NONE, rej);

    case ST_RETURN:
        if (in->at_rest_pos) {
            return out(ST_READY, ACT_OPEN_GRIPS, rej);   /* abre as garras ao chegar (proposta) */
        }
        return out(s, ACT_NONE, rej);

    case ST_FAULT:
        if (cmd == CMD_ACK && in->fault_cleared) {
            return out(ST_NOT_REF, ACT_NONE, RES_ACCEPTED);
        }
        return out(s, ACT_NONE, rej);

    default:
        return out(ST_FAULT, ACT_STOP_PULSES, rej);
    }
}
