# 0008 - Sequenciador (referência, fixar, ensaio, retorno)

Data: 2026-10-19. Estado: proposta implementada, **não validada no hardware**.

## Decisões do usuário
1. Referência: busca no sentido positivo a 300 mm/min até o sensor; recua devagar (60 mm/min) até soltar; volta a 60 mm/min até o sensor. O zero é onde o sensor fecha na aproximação lenta.
2. Números iniciais propostos por Claude (alteráveis em `machine_config.h`): ver tabela.
3. Válvula das garras simulada por LED em GP18 (pino 24).
4. Critério de ruptura mantido (90 % do máximo, 2 s contínuos); pode mudar depois dos ensaios com amostras reais.

5. Abortar durante o retorno (19/10/2026, revisa a decisão de 15/10): não interrompe. O carro termina o retorno e abre as garras sozinho. Parar no meio do retorno só por falha crítica (emergência, limite).

## Números propostos
| Parâmetro | Valor | Motivo |
|---|---|---|
| Busca / retorno | 300 mm/min | decisão do usuário |
| Aproximação / recuo | 60 mm/min | decisão do usuário; 5 ms de filtro = 5 um de incerteza |
| Afastamento além do sensor | 1,00 mm | garantir que a aproximação parte fora da zona do sensor |
| Curso máx. de busca / recuo / aproximação | 500 / 20 / 25 mm | evita varredura infinita; falha de referência |
| Tolerância de zero | 0,5 N | ruído do HX711 com filtro e deriva |
| Espera das garras | 500 ms | não há pressostato; ajustar à válvula real |
| Pré-carga aceita | -1,0 a +2,0 N | amostra fixada sem tração relevante |
| Velocidade do ensaio | 20 mm/min | ISO 1924-2 (faixa de taxa de deformação a confirmar com o comprimento de ensaio) |
| Curso máx. do ensaio | 30 mm | sem ruptura = resultado inválido (END_MAX_TRAVEL) |
| Amostra ausente | 20 mm sem 1 N | falha crítica `NO_SAMPLE` |

## Estrutura
`machine_fsm` (puro) -> `supervisor` (ciclo de 1 ms) -> `sequencer` (movimentos e eventos) -> `stepper_ctl` / `hal_grips`. O sequenciador abandona qualquer fase quando a máquina de estados sai do estado correspondente (falha, aborto), então não há movimento "órfão". Falha de segurança continua parando os pulsos no mesmo ciclo e não mexe nas garras (D14).

## Pendências
- Abertura de ensaio (usuário, 19/10/2026): 40 a 250 mm, padrão 100 mm, escolhida pelo operador; no sensor a abertura é 300 mm e o sentido + a aumenta. PRONTO = zero - (300 - abertura). Mudar a abertura com o carro referenciado não exige nova referência: o comando `goto` (código 9, extensão do Modbus, aprovada em 19/10/2026) reposiciona. Fixar e ensaiar exigem o carro parado na abertura escolhida. Falta conferir o curso até o limite mínimo (abertura 40 mm = 260 mm antes do sensor).
- Pressostato real das garras (hoje só tempo fixo).
- Registro dos resultados no Modbus (passo seguinte).
