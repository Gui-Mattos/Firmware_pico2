# Changelog

Formato: uma seção por versão (tag do git). v0.x = desenvolvimento antes da primeira versão funcional completa (v1.0).

## v0.2.0 (2026-10-19)
- **Célula de carga com HX711 por PIO** (GP6 = SCK, GP7 = DT), canal A, ganho 128. O módulo tem RATE fixo em 80 SPS; a taxa de saída é 80 / decimação (80, 40, 20, 10 SPS), padrão 80.
- Serviço `load_cell` (C puro): extensão de sinal de 24 bits, mediana de 3 + média, tara, calibração de dois pontos, kgf e N, detecção de módulo ausente (timeout 0,5 s), saturação e leitura congelada. Capacidade da célula configurável (1 a 200 kg), padrão 36 kg. Limite de sobrecarga proporcional à capacidade (5/6: 30 kgf para 36 kg, 8,33 kgf para 10 kg); `OVERLOAD_N` fixo continua para a célula padrão.
- Serviço `cal_store` + `hal_flash`: configuração e calibração em **2 setores de flash alternados** (contador, CRC-32, conferência por leitura de volta). Queda de energia na gravação não perde o registro anterior. Novo `crc32`.
- Interface de comandos pela USB (`app/cal_cli`): `show`, `cap`, `rate`, `tare`, `cal mass|zero|span|abort|save|erase`. A massa de calibração é escolhida antes; valores com unidade (500g, 2kg). Calibrar, tarar, gravar e apagar só em INIT, NAO_REF, PRONTO, CONCLUIDO e FALHA.
- `main.c`: lê o HX711, carrega a configuração da flash no boot e mostra `hx711=<status> bruto=<contagens> F=<kgf>` no heartbeat.
- Testes de PC: 8 executáveis. Novos: `crc32`, `load_cell` (1130 verificações), `cal_store` (370, com queda de energia e corrupção silenciosa simuladas em flash falsa) e `cal_cli` (127). Todos limpos com ASan/UBSan.
- Atenção: a sobrecarga ainda **não** está ligada à máquina de estados. Os limiares de calibração (2000, 10000 contagens) são propostas. Código do driver PIO e da flash **não testado no hardware**; compilado só pelo usuário.
- Decisão: `docs/decisoes/0005-hx711-calibracao-flash.md`.

## v0.1.2 (2026-10-19)
- Log USB: a identificação (versão do firmware e revisão do RP2350, com o aviso da errata E9) agora é **repetida a cada 10 s**, além do boot. Motivo: o terminal serial abre depois do boot (a espera de conexão é de 3 s) e o banner se perdia.
- Só `src/main.c` (função `print_identity`). Sem mudança em pinos, FSM, segurança ou temporização do laço de 1 ms.
- Testes de PC: os 4 executáveis seguem passando (249 verificações da FSM), inclusive com ASan/UBSan.
- Verificado: compilação OK e heartbeat a cada 500 ms na Pico 2 (v0.1.1, estado=1 NAO_REF). Não testado no hardware com esta versão.

## v0.1.1 (2026-10-15)
- Máquina de estados: **abortar durante o RETORNO para o motor e vai a PRONTO**, sem acionar a válvula (as garras ficam como estão). Antes, o abortar era aceito em RETORNO sem efeito. Decisão do usuário em 15/10/2026.
- Testes de PC: linhas novas na tabela, `test_abort_effects` (abortar em todos os estados) e `test_abort_return_is_a_pure_stop` (só para os pulsos; nenhuma outra ação). 249 verificações; também limpas com ASan/UBSan.
- Atenção: PRONTO agora pode ocorrer com as garras fechadas. Quem lê o estado (IHM) não deve supor garras abertas em PRONTO.
- Não testado no hardware.

## v0.1 (2026-10-15) esqueleto
- Estrutura em camadas (plano de arquitetura v0.3/v0.4): config, board, hal, drivers_pico2, services, app.
- Compila para a Pico 2 (Pico SDK 2.2.0, GCC 14.2.1): laço de 1 ms, LED de vida e log por USB. Sem movimento.
- Serviços testados no PC: `crc16_modbus`, `motion_profile` (1280 passos/mm), `test_end` (ruptura por queda mantida de 2 s; sobrecarga de 30 kgf = 294,2 N).
- Máquina de estados de supervisão `machine_fsm` (9 estados e 9 comandos com os códigos Modbus aprovados), com testes de todas as transições.
- Versão gravada no binário a partir de `git describe`.
- Testes de PC: 4 executáveis, ASan/UBSan opcionais.
- Não testado no hardware.
