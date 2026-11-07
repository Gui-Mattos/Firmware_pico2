# Protocolo JSON v1: Pico 2 ↔ GUI

Situação: v1, 25/10/2026. Implementado em `src/app/proto_json.c` (firmware v0.6.0-dev) e em `GUI_Pico_CSharp/src/TracaoGui.Core/Protocol` (GUI WPF). Liga e desliga em `src/config/proto_config.h` (`TRACAO_JSON_PROTOCOL`).

## 1. Transporte

| Item | Valor |
|---|---|
| Meio | USB 2.0 Full Speed, classe **CDC-ACM** (porta COM virtual). A taxa em baud é ignorada pela USB; a GUI abre a porta a 115200 8N1 por convenção |
| Enquadramento | **NDJSON**: um objeto JSON por linha, terminado em `\n` (o firmware aceita `\r\n`) |
| Codificação | UTF-8; nomes e códigos em ASCII sem acento |
| Tamanho | linha da GUI ≤ 159 caracteres; linha da Pico ≤ 319 |
| Convivência | o log de texto do firmware e os comandos de texto (`cal`, `st`, `jog + 60`…) continuam na mesma porta. **Linha que começa com `{` é do protocolo; qualquer outra é texto.** A GUI ignora linhas que não são JSON |
| Campo de tipo | todo objeto tem `"t"` |
| Compatibilidade | campos desconhecidos são ignorados pelos dois lados; um campo novo não quebra a versão. Mudança de significado = nova versão (`proto`) |

## 2. Mensagens da Pico para a GUI

| `t` | Quando | Para quê |
|---|---|---|
| `hello` | no boot e quando a GUI pede (`hello`) | identificação e constantes da máquina |
| `s` | a cada amostra filtrada do HX711 (80 Hz com decimação 1) | curva força × deslocamento |
| `st` | a cada 100 ms (10 Hz) e quando a GUI pede (`status`) | painel: estado, abertura, entradas, movimento |
| `evt` | mudança de estado (`e:"state"`) e falha nova (`e:"fault"`) | linha do tempo, alertas |
| `res` | fim de ensaio (ENSAIO → CONCLUÍDO) | resultado oficial do firmware |
| `ack` | resposta a cada comando | confirmação ou recusa com motivo |

### 2.1 `hello`
```json
{"t":"hello","proto":1,"dev":"tracao-fw","fw":"v0.6.0","cap_g":36000,"sps":80,"steps_mm":1280,"ref_open_mm":250,"gap_min":40,"gap_max":210}
```
`cap_g`: capacidade da célula (g). `sps`: amostras por segundo na saída. `ref_open_mm`: abertura entre garras com o carro no sensor de referência.

### 2.2 `s`: amostra (80 Hz)
```json
{"t":"s","seq":1842,"us":23045120,"f":12.431,"raw":-182345,"x":-120.0039,"d":2.3125}
```

| Campo | Tipo | Significado |
|---|---|---|
| `seq` | inteiro | contador de amostras; **um salto indica linha perdida** |
| `us` | inteiro | carimbo da amostra em µs desde o boot (vem do HX711, não do envio) |
| `f` | número ou `null` | força filtrada em N; `null` sem calibração |
| `raw` | inteiro | leitura bruta do HX711 (contagens) |
| `x` | número ou `null` | posição do carro em mm em relação ao zero do sensor; `null` sem referência |
| `d` | número ou `null` | deslocamento desde o início do ensaio, em mm (ENSAIO e CONCLUÍDO); senão `null` |

Abertura atual entre garras = `ref_open_mm + x`. Deformação (%) = `d / gap_set × 100`, com `gap_set` do `st`.
**Malha aberta:** `x` e `d` são passos comandados convertidos em mm (1280 passos/mm), sem encoder.

### 2.3 `st`: estado (10 Hz)
```json
{"t":"st","ms":512300,"state":5,"phase":"ensaio","mv":true,"ref":true,"gap":182.313,"gap_set":180,"grips":true,
 "in":{"ref":false,"lmin":false,"lmax":false,"estop":false},"flt":0,"lc":0,"cal":true,"f":12.431,"tare":0.284,"link":true,"txdrop":0,"t_test":6937}
```
(Uma linha só; quebrada aqui para leitura.)

| Campo | Significado |
|---|---|
| `ms` | tempo desde o boot (ms) |
| `state` | estado da máquina: 0 INICIALIZAÇÃO, 1 NÃO REFERENCIADO, 2 REFERENCIANDO, 3 PRONTO, 4 FIXANDO, 5 ENSAIO, 6 CONCLUÍDO, 7 RETORNO, 8 FALHA |
| `phase` | fase do sequenciador, em texto (`ocioso`, `ref: busca`, `ensaio`, `retorno`, `jog`…) |
| `mv` | `true` enquanto o motor recebe pulsos |
| `ref` | há um zero válido |
| `gap` | abertura atual entre as garras (mm); `null` sem referência |
| `gap_set` | abertura de ensaio escolhida (mm) |
| `grips` | válvula energizada (garras fechadas ou fechando). Sem pressostato: é o comando, não a medida |
| `in` | entradas filtradas, `true` = acionada: referência, limite mínimo, limite máximo, emergência (NF: fio rompido também aparece como acionado) |
| `flt` | falhas travadas (máscara): 1 limite mín., 2 limite máx., 4 emergência, 8 sobrecarga, 16 subfluxo do gerador, 32 amostra ausente |
| `lc` | estado do HX711: 0 OK, 1 sem dado, 2 tempo esgotado, 3 saturado, 4 congelado |
| `cal` | célula calibrada |
| `f` | última força filtrada (N), já descontada a tara |
| `tare` | força que a tara atual desconta (N); `0` sem tara; `null` sem calibração. A tara fica só na RAM: volta a `0` ao religar a placa ou ao aplicar nova calibração |
| `link` | a Pico recebeu alguma linha JSON válida da GUI no último 1 s |
| `txdrop` | linhas que a Pico descartou desde o boot porque o PC não lia a USB a tempo (v0.6.2: uma linha só sai inteira; a Pico nunca espera pelo PC). Na GUI e no script, deve ficar em 0 |
| `t_test` | tempo de ensaio em ms (só em ENSAIO); senão `null` |

### 2.4 `evt`
```json
{"t":"evt","e":"state","ms":512300,"from":4,"to":5}
{"t":"evt","e":"fault","ms":530120,"code":"sobrecarga da celula","bit":8}
```

### 2.5 `res`: resultado do ensaio
```json
{"t":"res","ms":540100,"end":"ruptura","fmax":152.334,"x_fmax":2.8125,"x_drop":2.9031,"travel":3.0500,"dur_ms":9150,"gap":180}
```
`end`: `ruptura` ou `curso_maximo` (sem ruptura: resultado inválido pela norma). Deslocamentos em mm desde o início do ensaio. `dur_ms`: duração do estado ENSAIO.

### 2.5b `cal`: estado da calibração (v0.6.2)
Resposta a `cal_info` e enviada depois de cada comando `cal`.
```json
{"t":"cal","cap_g":36000,"sps":80,"valid":true,"mass_g":20000,"zero":-33670,"span":8300000,"cpk":416683.5,"tare":0.000,
 "stored":true,"unsaved":false,"n":4,"ts":[1794067200,1793980000,0],"busy":null,"prog":0,"of":160,
 "mass_set":false,"mass_sel_g":0,"zero_ok":false}
```
| Campo | Significado |
|---|---|
| `cap_g`, `sps` | capacidade da célula (g) e taxa de saída |
| `valid`, `mass_g`, `zero`, `span`, `cpk` | calibração aplicada: massa usada, contagens no zero e com a massa, contagens por kgf |
| `tare` | tara atual (N) |
| `stored` | há registro na flash; `unsaved`: calibração nova aplicada e ainda não gravada (`cal save`) |
| `n` | número de calibrações gravadas (contador na flash; acompanha o aparelho) |
| `ts` | data/hora das 3 últimas calibrações, em s desde 1970 (UTC), a mais recente primeiro; `0` = sem data (gravada pelo terminal) |
| `busy`, `prog`, `of` | captura em andamento (`"zero"`, `"span"` ou `null`) e progresso em amostras |
| `mass_set`, `mass_sel_g`, `zero_ok` | etapa da calibração em andamento (`cal mass` feito, massa escolhida, `cal zero` feito) |

### 2.6 `ack`
```json
{"t":"ack","id":17,"c":"clamp","ok":false,"res":1,"why":"recusado_no_estado"}
```

| `res` | Significado | `why` típicos |
|---|---|---|
| 0 | aceito | `null` |
| 1 | recusado pelo estado | `recusado_no_estado`, `estado_ou_sentido_bloqueado`, `causa_ainda_presente` (ack) |
| 2 | parâmetro inválido | `parametro_invalido`, `velocidade_fora_da_faixa`, `fora_da_faixa_ou_ocupado`, erros de leitura: `json_invalido`, `linha_longa`, `tipo_desconhecido`, `comando_desconhecido`, `dir_invalido`, `velocidade_invalida`, `abertura_invalida`, `id_invalido` |
| 3 | ocupado | `ocupado`, `carro_ocupado` |

Aceito quer dizer que a máquina de estados aceitou; o resultado do movimento chega pelos `evt` e pelo `st`.

## 3. Mensagens da GUI para a Pico

### 3.1 Comando
```json
{"t":"cmd","id":17,"c":"clamp"}
```
`id`: inteiro escolhido pela GUI (sobe a cada comando); volta no `ack`. Um comando da máquina por ciclo de 1 ms; os seguintes esperam o próximo ciclo (fila de 4).

| `c` | Parâmetros | Efeito | Estados em que é aceito |
|---|---|---|---|
| `ref` | | referenciar | NÃO REF, PRONTO (garras abertas, limites OK) |
| `gap` | `mm` (inteiro 40–210; a faixa vem no `hello`) | abertura de ensaio; **fica gravada na flash** e volta ao religar (v0.6.1) | fora de movimento; vale no próximo `goto`, `ref` ou `return` |
| `goto` | | levar o carro à abertura de ensaio | PRONTO |
| `clamp` | | fechar as garras (exige força ≈ 0 e carro na abertura) | PRONTO |
| `test` | | iniciar o ensaio (exige pré-carga entre −1 e +2 N) | FIXANDO |
| `abort` | | abortar: em PRONTO para o motor; em FIXANDO abre as garras; em ENSAIO para e inicia o retorno; no RETORNO é aceito e ignorado | REFERENCIANDO, PRONTO, FIXANDO, ENSAIO, RETORNO |
| `return` | | voltar à abertura de ensaio e abrir as garras | CONCLUÍDO; NÃO REF/PRONTO com zero válido |
| `open` | | abrir as garras | NÃO REF, PRONTO, CONCLUÍDO |
| `ack` | | reconhecer a falha (só se a causa sumiu) | FALHA |
| `jog` | `dir` (1 ou −1), `v` (mm/min) | movimento manual | PRONTO (1–300 mm/min), FALHA (≤ 60 mm/min, só no sentido que libera) |
| `jog_stop` | | parar o jog (parar é sempre permitido) | todos |
| `hello` | | pedir `hello` | todos |
| `status` | | pedir um `st` imediato | todos |
| `tare` | | zerar a leitura de força (tara). Recusas no `ack`: `recusado_no_estado`, `carro_ocupado`, `garras_fechadas`, `sem_calibracao`, `celula_sem_leitura`, `tara_fora_da_faixa` (leitura sem tara a mais de 4 % da capacidade do zero da calibração: 1,44 kgf para 36 kg) | NÃO REF, PRONTO, CONCLUÍDO, com o carro parado e as garras abertas |

**Por que a tara tem regras.** A tara também desloca a força bruta usada na detecção de sobrecarga. Tarar com carga real (amostra presa, carro puxando) esconderia força e subiria o limite efetivo de sobrecarga. Um desvio do zero maior que 4 % da capacidade indica carga real ou calibração errada: recalibrar (CLI `cal`), não tarar. Regras em `src/app/tare_guard.h`.

**Calibração pela GUI (v0.6.2):**

| `c` | Parâmetros | Efeito |
|---|---|---|
| `cal` | `line`: uma linha do CLI de calibração (`show`, `cap 36kg`, `rate 80`, `tare`, `cal mass 20kg`, `cal zero`, `cal span`, `cal abort`, `cal save`, `cal erase`); `ts` (opcional): data/hora em s desde 1970 (UTC), gravada no próximo `cal save` | executa a linha como se viesse do terminal. A resposta em texto sai como linha de log (não JSON); depois sai uma mensagem `cal`. Comandos de bancada (`mov`, `ref`...) são recusados: `comando_de_calibracao_invalido`. As regras de estado do CLI continuam valendo (sem ensaio e com o carro parado) |
| `cal_info` | | pede uma mensagem `cal` |

O `cal save` depois de uma calibração nova (zero e span aceitos) soma 1 ao contador e grava a data recebida em `ts`. Gravar sem calibração nova (por exemplo, só a taxa) não conta. A Pico não tem relógio: sem `ts` (terminal), a calibração fica "sem data".

### 3.2 Jog com homem-morto
Enquanto o botão de jog estiver pressionado, a GUI **reenvia o mesmo `jog` a cada 200 ms**. Sem renovação por 500 ms (`JOG_TIMEOUT_MS`), o sequenciador para o carro sozinho. Ao soltar, a GUI envia `jog_stop`. A renovação no mesmo sentido não gera `ack`; só a partida, a troca de sentido e a recusa.
```json
{"t":"cmd","id":31,"c":"jog","dir":-1,"v":60}
{"t":"cmd","id":32,"c":"jog_stop"}
```

### 3.3 Sinal de vida
```json
{"t":"hb","id":204}
```
A cada 250 ms. Serve só para o campo `link` do `st`: **a perda do enlace não para o ensaio** (decisão de 25/10/2026; autoridade local da Pico). O jog para pelo homem-morto acima.

## 4. Sequência típica de um ensaio

| GUI envia | Pico responde |
|---|---|
| `{"t":"cmd","id":1,"c":"hello"}` | `hello` |
| `{"t":"cmd","id":2,"c":"ref"}` | `ack` ok; `evt` 1→2; `st` com `phase` da referência; `evt` 2→3 |
| `{"t":"cmd","id":3,"c":"gap","mm":180}` | `ack` ok |
| `{"t":"cmd","id":4,"c":"goto"}` | `ack` ok; `st.mv` true até chegar; `st.gap` ≈ 180 |
| (operador posiciona a amostra) `{"t":"cmd","id":5,"c":"clamp"}` | `ack` ok; `evt` 3→4; `st.grips` true |
| `{"t":"cmd","id":6,"c":"test"}` (após 500 ms) | `ack` ok; `evt` 4→5; `s` a 80 Hz com `d` |
| | ruptura: `evt` 5→6; `res` |
| `{"t":"cmd","id":7,"c":"return"}` | `ack` ok; `evt` 6→7; ao chegar, `evt` 7→3 e garras abertas |

## 5. Limites e riscos conhecidos
- Carga da USB: cerca de 90 caracteres × 80 Hz + 250 × 10 Hz ≈ 10 kB/s, bem abaixo da USB Full Speed. **Medir na bancada** que o laço continua dentro de 1 ms com a GUI conectada (impressão por `printf` da `pico_stdio_usb`).
- Se a GUI deixar a porta aberta sem ler, a `pico_stdio_usb` pode esperar o tempo de saída configurado. Fechar a porta resolve; a GUI lê continuamente.
- `x` e `d` vêm dos passos comandados (malha aberta): incluem a complacência da máquina e não detectam perda de passos.
