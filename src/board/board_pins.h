#ifndef BOARD_PINS_H
#define BOARD_PINS_H
/*
 * Alocação de pinos da Raspberry Pi Pico 2 (plano v0.3, Seção 5).
 * Proposta a confirmar no esquema elétrico. NÃO usar GPIO23, 24, 29 (funções internas
 * da placa); GPIO25 é o LED da placa.
 *
 * Stepping A2 (errata RP2350-E9): o pull-down interno não funciona. Entradas usam
 * pull-up interno; onde for preciso nível baixo por padrão, usar resistor externo
 * de 8,2 kOhm ou menos (usamos 4,7 kOhm).
 */
#define PIN_MODBUS_TX        0   /* UART0 TX */
#define PIN_MODBUS_RX        1   /* UART0 RX */
#define PIN_RS485_DE         2   /* DE/RE, ativo em alto, liberado após o último bit */

#define PIN_HX711_SCK        6   /* PIO0 SM0 */
#define PIN_HX711_DOUT       7   /* PIO0 SM0 (pinos adjacentes) */

#define PIN_DRV_STEP        10   /* PIO1 SM0, via MOSFET para PUL- do DM542 */
#define PIN_DRV_DIR         11   /* via MOSFET */
#define PIN_DRV_ENA         12   /* via BC547B (como STEP/DIR); coletor no ENA-, ENA+ no 5 V; pull-DOWN 4,7 kOhm base-GND */
/* CONFIRMADO na bancada (19/10/2026, comando `ena`): GPIO alto = transistor ligado = eixo LIVRE (driver desabilitado);
 * GPIO baixo = eixo PRESO (driver habilitado). Logo ACTIVE_HIGH 0. O pull-down da base mantem o driver habilitado
 * no reset e com o GPIO flutuante. */
#define DRV_ENA_ACTIVE_HIGH  0

#define DRV_DIR_FORWARD_LEVEL 1  /* nivel de DIR para o sentido positivo (+); conferir o sentido na bancada */

#define PIN_IN_REF          14   /* sensor óptico de referência */
#define PIN_IN_LIMIT_MIN    15   /* NF: nível baixo = fechado = OK */
#define PIN_IN_LIMIT_MAX    16   /* NF */
#define PIN_IN_ESTOP_MON    17   /* só monitora; o corte de potência é por hardware */

#define PIN_OUT_GRIPS       18   /* válvula única: ALTO = energizada = garras FECHADAS.
                                  * Sem energia (reset, queda): garras ABERTAS. Pull-down externo 4,7 kOhm. */
#define PIN_IN_PRESSURE     19   /* reservado: pressostato */

#define PIN_LED_RUN         20
#define PIN_LED_FAULT       21
#define PIN_BUZZER          22

/* GPIO26 a 28: ADC, reservados (sensor de pressão analógico) */

#endif
