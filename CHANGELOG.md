# Changelog

Formato: uma seção por versão (tag do git). v0.x = desenvolvimento antes da primeira versão funcional completa (v1.0).

## v0.1 (2026-10-15) esqueleto
- Estrutura em camadas (plano de arquitetura v0.3/v0.4): config, board, hal, drivers_pico2, services, app.
- Compila para a Pico 2 (Pico SDK 2.2.0, GCC 14.2.1): laço de 1 ms, LED de vida e log por USB. Sem movimento.
- Serviços testados no PC: `crc16_modbus`, `motion_profile` (1280 passos/mm), `test_end` (ruptura por queda mantida de 2 s; sobrecarga de 30 kgf = 294,2 N).
- Máquina de estados de supervisão `machine_fsm` (9 estados e 9 comandos com os códigos Modbus aprovados), com testes de todas as transições.
- Versão gravada no binário a partir de `git describe`.
- Testes de PC: 4 executáveis, ASan/UBSan opcionais.
- Não testado no hardware.
