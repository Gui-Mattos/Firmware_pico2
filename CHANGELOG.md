# Changelog

Formato: uma seção por versão (tag do git). v0.x = desenvolvimento antes da primeira versão funcional completa (v1.0).

## v0.6.2-dev (não publicada, 2026-11-07)
- **Calibração pela GUI** (pedido do usuário: a telemetria pela serial não deixava calibrar pelo terminal). Comandos JSON `cal` (uma linha do CLI de calibração, só `show`, `cap`, `rate`, `tare`, `cal ...`; nunca os de bancada) e `cal_info`; mensagem `cal` com o estado estruturado (calibração aplicada, captura em andamento com progresso, etapa, contador e datas). `cal_cli_exec()` e `cal_cli_line_allowed()` (inline, para o `proto_json` usar sem depender do CLI).
- **Contador de calibrações e data/hora das 3 últimas na flash**: registro do `cal_store` versão 2 (52 bytes: contador e 3 datas em s desde 1970, CRC no byte 48). O registro versão 1 (v0.6.1) continua sendo lido, sem perder calibração nem abertura; a próxima gravação já sai na versão 2. Um `cal save` só conta quando há calibração nova (zero e span aceitos); a data vem da GUI no comando (`ts`), porque a Pico não tem relógio. Pelo terminal a calibração fica "sem data". `cal save` e a gravação da abertura preservam o histórico; `cal erase` apaga tudo.
- `show` mostra o número de calibrações gravadas e avisa se há calibração nova não gravada.
- Testes de PC: `cal_store` 539 (versão 2, compatibilidade com a versão 1, histórico), `cal_cli` 157 (contador, data usada uma vez só, gravação sem calibração nova não conta, calibração recusada não fica pendente, linha da GUI com maiúsculas, comandos de bancada recusados), `proto_json` 122 (comandos `cal`/`cal_info`, pior caso da mensagem `cal`). 18 executáveis passando com ASan/UBSan; `main.c` com `-fsyntax-only -Wconversion -Werror`.
- **A conferir na bancada:** calibrar a PW6C3 pela guia Calibração; contador e data depois de religar.

## v0.6.1 (validada na bancada em 2026-11-07)
- Bancada (usuário): depois de referenciar, a abertura entre as garras no sensor mede exatamente 250 mm; abertura de 180 mm escolhida e alcançada com medida exata. Abertura máxima de 210 mm autorizada pelo usuário.
- Teste do cabo: a Pico reiniciava ao retirar a USB porque era alimentada só por ela (usuário, 07/11/2026). Não é falha do firmware.

### Desenvolvimento (v0.6.1-dev)
- **Abertura no sensor de referência: 250 mm** (era 300 mm; decisão do usuário, 07/11/2026). `REF_OPENING_MM` = 250. A posição de PRONTO continua zero - (abertura no sensor - abertura de ensaio): padrão 100 mm = 150 mm antes do sensor.
- **Abertura de ensaio máxima: 210 mm** (era 250). O ensaio anda até 30 mm no sentido que abre e não pode chegar ao sensor: 250 - 30 - 10 mm de margem (`GAP_SENSOR_MARGIN_MM`). `_Static_assert` em `machine_config.h` impede uma combinação que passe do sensor. A faixa vai no `hello` (`gap_max`) e a GUI a usa. A abertura de 180 mm da norma (T-10, T-11) continua dentro da faixa.
- **Abertura de ensaio gravada na flash** (pedido do usuário): usa os 2 bytes que eram reservados (e gravados em 0) do registro do `cal_store`, por isso a versão do registro não mudou e **a calibração já gravada continua válida** (registro antigo = abertura não definida = padrão 100 mm). Gravada quando muda (comando `gap` da GUI ou da bancada), assim que a flash pode ser usada: sem ensaio (INIT, NAO_REF, PRONTO, CONCLUIDO, FALHA) e com o carro parado. `cal save` preserva a abertura gravada; `cal erase` apaga tudo, inclusive ela. Lida no boot e aplicada depois do `sup_init`; valor fora da faixa é ignorado (fica o padrão e a flash é corrigida).
- Testes de PC: `cal_store` com a abertura (codificação nos bytes 18–19, registro antigo, gravar a abertura sem mexer na calibração, `cal erase`), 395 verificações; `sequencer` e `bench_cli` com as aberturas calculadas a partir de `REF_OPENING_MM`. 18 executáveis passando com ASan/UBSan; `main.c` conferido com `-fsyntax-only -Wconversion -Werror`.
- **A conferir na bancada:** depois de referenciar, a abertura real entre as garras no sensor é 250 mm (medir com régua/paquímetro); escolher uma abertura na GUI, desligar e religar: a mesma abertura volta (log `abertura de ensaio da flash: N mm`).

## v0.6.0 (validada na bancada em 2026-11-07)
- Bancada (usuário, 07/11/2026): jog pela GUI para ao soltar e ao retirar o cabo; GUI conectada por 1 h sem nenhuma amostra perdida; o ensaio continua sem o cabo; botão de tara funcionando.

### Desenvolvimento (2026-10-25 a 2026-11-07)
- **Protocolo JSON v1** pela USB CDC (`app/proto_json`, `config/proto_config.h`, especificação em `docs/protocolo-json-v1.md`), para a nova GUI em WPF. Uma mensagem por linha (NDJSON); linha que começa com `{` é do protocolo, as outras continuam indo para o CLI de texto.
- Telemetria: `s` a cada amostra filtrada (80 Hz: força, bruto, posição, deslocamento desde o início do ensaio), `st` a 10 Hz (estado, fase, movimento, abertura atual, entradas, garras, falhas, célula, tempo de ensaio), `evt` (estado, falha), `res` (resultado do ensaio), `hello`.
- Comandos: `ref`, `gap`, `goto`, `clamp`, `test`, `abort`, `return`, `open`, `ack`, `jog`, `jog_stop`, `hello`, `status`, com `ack` (aceito/recusado e motivo). Um comando da máquina por ciclo; quem decide continua sendo a máquina de estados.
- Jog: a GUI renova o comando a cada 200 ms; vale o homem-morto existente do sequenciador (500 ms). `jog_stop` para o motor só se a fase for jog. Sinal de vida `hb` só alimenta o campo `link`: **a perda do enlace não para o ensaio** (decisão do usuário, 25/10/2026).
- Testes de PC: novo `proto_json` (94 verificações: comandos, parâmetros, linhas inválidas, roteamento texto/JSON com `\r\n`, linha longa, fila cheia, formatação e pior caso de tamanho). 17 executáveis passando, também com ASan/UBSan.
- **Tara pela GUI** (2026-11-07, pedido do usuário): comando JSON `tare` e campo `tare` (N) no `st`. Regras em `app/tare_guard` (novo, C puro): só em NAO_REF, PRONTO ou CONCLUIDO, com o carro parado, garras abertas, célula calibrada e leitor OK, e com a leitura sem tara a no máximo `TARE_MAX_PERCENT` (4 %, em `machine_config.h`) da capacidade em relação ao zero da calibração. Motivo: a tara também desloca a força bruta da detecção de sobrecarga. A tara continua só na RAM. O comando de texto `tare` do CLI de calibração não mudou: continua só com a regra de estado do CLI (uso de bancada).
- Testes de PC: novo `tare_guard` (51 verificações: estados, carro em movimento, garras, faixa de ±4 % medida sem a tara, célula sem calibração/sem leitura/saturada, recusa não altera a tara); `proto_json` com o comando `tare` e o campo `tare` (102). 18 executáveis passando com ASan/UBSan.
- **A conferir na bancada (revisão humana):** tara pela GUI com a célula real (leitura volta a ~0 N; recusa com as garras fechadas); tempo do laço com a GUI conectada (impressão a 80 Hz), comportamento com a porta aberta sem leitura, jog pela GUI (homem-morto ao soltar o botão e ao desconectar o cabo). Não testado no hardware.

## v0.5.1 (2026-10-19)
- **Jog** (usado na calibração da célula de carga; o operador escolhe a velocidade): comandos JOG_POS (6) e JOG_NEG (7) da máquina de estados, aceitos em PRONTO e FALHA. A velocidade viaja junto com o comando (`jog_speed_x100`; o registrador será definido no passo do Modbus). Faixa: 1 a 300 mm/min em PRONTO; em FALHA até 60 mm/min. Fora da faixa: `RES_BAD_PARAM`; carro ocupado (reposicionando): `RES_BUSY`; sentido bloqueado pela segurança: recusado.
- **Homem-morto na Pico**: o mestre precisa renovar o comando; sem renovação por 500 ms (`JOG_TIMEOUT_MS`) o carro para. Renovar com a mesma direção só renova; direção oposta para e parte no outro sentido. Abortar ou falha encerra o jog. Durante o jog `ref`, `clamp`, `goto` etc. são recusados; depois do jog o carro está fora da abertura de ensaio: `goto` ou `return`.
- Bancada: `jog + 60`, `jog - 60`, `jog + 120` (velocidade em mm/min, sem unidade), `jog 0` (a bancada renova o comando a cada ciclo, no lugar do mestre; `stop` também encerra).
- `open` (código 10): **aprovado pelo usuário em 19/10/2026**. Garras: **sem pressostato** (decisão do usuário): a pressão é vista num manômetro com regulador de fluxo; o tempo fixo de 500 ms continua valendo.
- Testes de PC: `sequencer` 6.2 mil verificações (jog: homem-morto, inversão, velocidades, estados, limite e liberação em FALHA), `bench_cli` 91. Mutações plantadas no jog pegas (1 equivalente: a checagem de segurança repetida em `start_move`).

## v0.5.0 (2026-10-19)
- **Sequenciador** (`app/sequencer`) e **supervisor** (`app/supervisor`, o ciclo de 1 ms tirado do `main` para ser testável no PC). A máquina de estados continua pura; o sequenciador executa as ações dela com o motor e as garras e devolve os eventos (referência feita/falhou, garras fechadas, zero e pré-carga OK, fim do ensaio, chegada ao repouso).
- **Referenciamento** (decisão do usuário): sentido + a 300 mm/min até o sensor; recua a 60 mm/min até soltar o sensor e mais 1,00 mm; volta a 60 mm/min até o sensor; a posição em que o sensor fecha é o ZERO. Se já estiver sobre o sensor, só recua. Falha (vira FALHA, ACK leva a NAO_REF): sensor não achado em 500 mm, não soltou em 20 mm, não achado na aproximação de 25 mm, ou movimento recusado.
- **Fixar**: exige força em zero (|F| <= 0,5 N), identificação da amostra OK e energiza a válvula (**GP18, pino 24**, alto = fechadas). Ensaio exige 500 ms depois do fechamento e pré-carga entre -1,0 e +2,0 N.
- **Ensaio**: 20 mm/min no sentido que aumenta a força, curso máximo 30 mm. Critério de ruptura inalterado (queda a 90 % do máximo por 2 s contínuos). Registra Fmax, deslocamento no máximo, deslocamento no início da queda e curso total (log `ENSAIO CONCLUIDO`). Sem ruptura até o curso máximo: DONE com `END_MAX_TRAVEL`.
- **Amostra ausente**: 20 mm de deslocamento sem a força passar de 1 N é falha crítica nova (`SAFE_F_NO_SAMPLE`); os pulsos param e as garras ficam como estão.
- **Abertura de ensaio** (decisão do usuário): no sensor a abertura entre garras é 300 mm; o sentido + do motor aumenta a abertura e a força (garra móvel puxa a amostra). O operador escolhe a abertura de 40 a 250 mm (padrão 100 mm; comando `gap <mm>`). Depois da referência o carro vai à posição de PRONTO = zero - (300 - abertura) (padrão: 200 mm antes do sensor), onde se prende a amostra. `gap` só guarda o valor; o comando de reposicionamento `goto` (novo código de comando 9, `CMD_GOTO_GAP`, em PRONTO) leva o carro à abertura, sem nova referência. `ref` e `return` também vão para ela. **Fixar e ensaiar só são aceitos com o carro parado na abertura escolhida** (tolerância 3 passos); durante o reposicionamento só `abort` (que para o motor) é aceito. O código 9 é extensão do registrador de comandos Modbus: aprovado pelo usuário em 19/10/2026.
- **Abrir garras** (`open`, código de comando 10, extensão do Modbus A APROVAR): aceito em NAO_REF, PRONTO e FIM, para recuperar depois de uma falha (as garras ficam fechadas e `ack` leva a NAO_REF). `ref` e `goto` são recusados com as garras fechadas, para não puxar a amostra. Sequência de recuperação: `ack`, `open`, `ref`. **`return` também é aceito em NAO_REF e PRONTO** quando o zero ainda é válido (a referência não foi perdida): leva o carro de volta à abertura de ensaio sem referenciar de novo e abre as garras ao chegar (`ack`, `return`). Se a referência falhou ou nunca foi feita, `return` é recusado. Depois de emergência (alimentação cortada) o motor pode ter perdido passos: se houver dúvida, use `ref`.
- **Retorno**: 300 mm/min até a posição de PRONTO (a da abertura escolhida); ao chegar abre as garras. Abortar durante o retorno **não o interrompe** (decisão do usuário em 19/10/2026, revisa a de 15/10): o carro termina o retorno e abre as garras sozinho. Parar no meio do retorno: emergência ou limite.
- `hal_grips` / `drivers_pico2/grips_pico.c`: saída GP18, nível baixo antes de virar saída (sem pulso ao ligar).
- Bancada (`TRACAO_BENCH_COMMANDS 1`): comandos `ref`, `clamp`, `test`, `abort`, `return` e `st` (estado, fase, posição em mm a partir do zero, garras).
- Testes de PC: 16 executáveis (`machine_fsm` 275 verificações, `sequencer` 150; mutações do `at_gap_pos` pegas). Novo `sequencer` (mundo simulado com sensor, limites e célula: referência normal/repetida/sobre o sensor/sem sensor/limite na busca, aborto, pré-condições de fixar, ensaio com ruptura e retorno, aborto no ensaio e no retorno, amostra ausente, curso máximo, emergência no ensaio). 9 mutações plantadas, todas pegas.
- **Atenção:** Todos os números do sequenciador são propostas iniciais em `machine_config.h`. Sentido + aumenta a força (confirmado pelo usuário). Ainda não conferido: limite mínimo longe o bastante para abertura de 40 mm (260 mm antes do sensor). Parada imediata a 300 mm/min na busca do sensor: se o motor perder passo, a segunda aproximação a 60 mm/min não é afetada (define o zero). Polaridade do ENA confirmada na bancada: GP12 alto = eixo livre, baixo = preso (`DRV_ENA_ACTIVE_HIGH 0`). Não testado no hardware.

## v0.4.0 (2026-10-19)
- **Entradas** (`app/inputs_ctl`, `hal_inputs`, `drivers_pico2/inputs_pico.c`): referência GP14, limite mínimo GP15, limite máximo GP16 e monitor de emergência GP17, todos ligados ao GND com pull-up interno. Limites e emergência são NF: fechado = baixo = OK; aberto ou fio rompido = alto = acionado. Referência: nível baixo = detectado (botão ou sensor NPN). Polaridades e tempos em `machine_config.h`.
- Filtro de contato (`services/debounce`): 5 ms (limites e referência) e 2 ms (emergência), por leitura a cada 1 ms. A primeira leitura depois do boot é adotada sem filtro: limite aberto no boot já vira falha e entrada fechada não gera falha falsa.
- **Segurança** (`services/safety`): falhas críticas travadas (limite mínimo, limite máximo, emergência, sobrecarga, subfluxo do gerador de passos). Falha nova: os pulsos param no mesmo ciclo, o driver segue habilitado, as garras ficam como estão (D14). O reconhecimento só limpa se a causa sumiu. Sobrecarga: 2 amostras BRUTAS seguidas >= limite proporcional à capacidade (5/6; 8,33 kgf para a célula de 10 kg), só com célula calibrada.
- **JOG restrito em falha**: nunca em direção a um limite acionado; em limite travado só o sentido que libera (os dois limites ou emergência: nenhum); em sobrecarga só o sentido que reduz a força; a no máximo 60 mm/min.
- `main.c` agora roda a máquina de estados a cada ciclo (falha crítica leva a FALHA, ACK leva a NAO_REF) e imprime `FALHA: ...` e `estado a -> b`.
- Bancada (com `TRACAO_BENCH_COMMANDS 1`): `in` mostra as entradas e as falhas travadas; `ack` reconhece; `mov` obedece à segurança.
- Testes de PC: 15 executáveis. Novos: `debounce` (23), `safety` (65), `inputs_ctl` (25) e extensão de `bench_cli` (59). Mutações plantadas (JOG, reconhecimento, sobrecarga, filtro, primeira leitura) pegas; 2 mutantes equivalentes (regra redundante de limite ativo).
- **Atenção:** entradas lidas por varredura a cada 1 ms (o plano previa IRQ): reação de limite <= 6 ms, de emergência <= 3 ms (a emergência física corta a potência por hardware). Sentido de força e posição dos limites (`DIR_POSITIVE_INCREASES_FORCE`, mínimo no lado negativo) são suposições. Sem ligar GP14-17 como descrito o firmware entra em FALHA no boot (GP17 solto = emergência acionada). Não testado no hardware.

## v0.3.0 (2026-10-19)
- **Gerador de pulsos de passo por PIO** (PIO1 SM0, relógio de 1 MHz). STEP = GP10 (alto = pulso ativo no MOSFET), DIR = GP11, ENA = GP12 (nível alto antes de virar saída, sem glitch). Pulso de 5 us em alto, baixo >= 5 us, período mínimo 10 us, DIR/ENA 20 us antes do primeiro pulso.
- Perfil trapezoidal em forma fechada (`services/step_gen`): f(n) = min(cruzeiro, raiz(fs^2 + 2 a n), raiz(fs^2 + 2 a (N-1-n))); período em us com resto fracionário (Q16), então 20 mm/min dá média de 2343,75 us. Aceleração padrão 10 mm/s2, partida a 50 Hz (primeiro e último intervalo = 20 ms).
- **Anel de 128 períodos** (`services/period_ring`, um produtor e um consumidor): o tick de 1 ms abastece, a interrupção "fim de passo" da PIO conta a posição e reabastece a FIFO de 8. Sem período, a PIO para com STEP baixo; `stepper_ctl` detecta o subfluxo (TXSTALL com passos pendentes), para na hora e marca `MV_UNDERFLOW`.
- `app/stepper_ctl`: um movimento por vez, passos com sinal, parada imediata a qualquer momento (STEP forçado a baixo, FIFO e anel limpos, ENA mantido; incerteza de +-1 passo).
- Durante o movimento o `cal_cli` recebe ST_TEST: nada de apagar/gravar flash (trava o processador por dezenas de ms e esvaziaria o anel).
- **Comandos de bancada** (só com `TRACAO_BENCH_COMMANDS 1` em `src/config/bench_config.h`; padrão 0): `mov <passos> <400hz|20mm/min> [acc]`, `stop`, `pos`, `meter`. Limite de bancada 6400 Hz (o plano dizia 2 kHz; 6,4 kHz é o retorno de 300 mm/min e o T-04 precisa desse patamar).
- **Medidor de pulsos** (PIO0 SM1, 40 ns por contagem, só bancada) lê o pino STEP e mede largura, jitter e quantidade: autoteste do T-04 sem osciloscópio nem analisador lógico.
- Testes de PC: 12 executáveis. Novos: `period_ring` (111171 verificações), `step_gen` (27152), `stepper_ctl` (3036; HAL falso que imita a PIO, com subfluxo injetado) e `bench_cli` (44). Todos limpos com ASan/UBSan. Os três programas .pio foram montados com o pioasm do SDK sem erro.
- Atenção: drivers `stepper_pio.c` e `pulse_meter_pio.c` **não compilados contra o SDK nem testados no hardware**. Sentido de DIR (`DRV_DIR_FORWARD_LEVEL`) e polaridade do ENA a conferir na bancada **antes de ligar o motor**. Primeiros testes sempre sem o motor no DM542.
- Decisão: `docs/decisoes/0006-gerador-de-passos-pio.md`. Procedimento: `docs/validacao/0002-gerador-de-passos-procedimento.md`.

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
