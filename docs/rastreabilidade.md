# Rastreabilidade (requisito -> módulo -> teste)

| Requisito | Módulo | Teste | Estado |
|---|---|---|---|
| RF-02 / RN-01 velocidade 20 ± 5 mm/min | `services/motion_profile`, `services/step_gen`, `services/period_ring`, `app/stepper_ctl`, `drivers_pico2/stepper_pio` (+ `pulse_meter_pio` na bancada) | `tests/test_motion_profile.c`, `test_step_gen.c`, `test_period_ring.c`, `test_stepper_ctl.c`; medidor de pulsos (T-04) `docs/validacao/0002-gerador-de-passos-procedimento.md` | PC: ok; bancada: pendente |
| RF-03 referenciar e limitar | `app/machine_fsm` (transições); sequenciador e segurança ainda não existem | `tests/test_machine_fsm.c`; T-05, T-06 | parcial |
| RF-01 força máxima e ruptura | `services/test_end` | `tests/test_test_end.c`; T-03, T-10 | PC: ok; bancada: pendente |
| RF-01 medir a força (célula + HX711, calibração persistente) | `services/load_cell`, `services/cal_store`, `app/cal_cli`, `drivers_pico2/hx711_pio`, `flash_pico` | `tests/test_load_cell.c`, `test_cal_store.c`, `test_cal_cli.c`; `docs/validacao/0001-hx711-bancada-2026-10-19.md` (0,5, 1 e 2 kg) | PC: ok; bancada: leitura e calibração ok (19/10/2026); persistência após reset: pendente |
| RF-03 limites e emergência (T-05, T-06) | `services/debounce`, `services/safety`, `app/inputs_ctl`, `drivers_pico2/inputs_pico` | `tests/test_debounce.c`, `test_safety.c`, `test_inputs_ctl.c`, `test_bench_cli.c`; `docs/validacao/0003-entradas-seguranca-procedimento.md`, `0003-entradas-seguranca-resultados-2026-10-19.md` | PC: ok; bancada: 12 testes ok (19/10/2026), sem valores medidos |
| RF-04 fixar sem dano ou deslizamento | `app/machine_fsm` (CLAMPING, ações da válvula); driver da válvula ainda não existe | `tests/test_machine_fsm.c`; T-07 | parcial |
| RF-05 comandos pela IHM | `app/machine_fsm` (códigos Modbus) | `tests/test_machine_fsm.c`; T-08 | parcial |
| RF-06 controle seguro sem RPi | `app/machine_fsm` (falha crítica) | `tests/test_machine_fsm.c` | PC: ok |
| T-08 Modbus robusto | `services/crc16`; mestre ainda não existe | `tests/test_crc16.c` | parcial |
