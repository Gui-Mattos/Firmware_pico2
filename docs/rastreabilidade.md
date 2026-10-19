# Rastreabilidade (requisito -> módulo -> teste)

| Requisito | Módulo | Teste | Estado |
|---|---|---|---|
| RF-02 / RN-01 velocidade 20 ± 5 mm/min | `services/motion_profile` | `tests/test_motion_profile.c`; analisador lógico (T-04) | PC: ok; bancada: pendente |
| RF-03 referenciar e limitar | `app/machine_fsm` (transições); sequenciador e segurança ainda não existem | `tests/test_machine_fsm.c`; T-05, T-06 | parcial |
| RF-01 força máxima e ruptura | `services/test_end` | `tests/test_test_end.c`; T-03, T-10 | PC: ok; bancada: pendente |
| RF-01 medir a força (célula + HX711, calibração persistente) | `services/load_cell`, `services/cal_store`, `app/cal_cli`, `drivers_pico2/hx711_pio`, `flash_pico` | `tests/test_load_cell.c`, `test_cal_store.c`, `test_cal_cli.c`; calibração com massa conhecida na bancada | PC: ok; bancada: pendente |
| RF-04 fixar sem dano ou deslizamento | `app/machine_fsm` (CLAMPING, ações da válvula); driver da válvula ainda não existe | `tests/test_machine_fsm.c`; T-07 | parcial |
| RF-05 comandos pela IHM | `app/machine_fsm` (códigos Modbus) | `tests/test_machine_fsm.c`; T-08 | parcial |
| RF-06 controle seguro sem RPi | `app/machine_fsm` (falha crítica) | `tests/test_machine_fsm.c` | PC: ok |
| T-08 Modbus robusto | `services/crc16`; mestre ainda não existe | `tests/test_crc16.c` | parcial |
