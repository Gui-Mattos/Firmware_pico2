# 0001 Arquitetura em camadas
Data: 2026-10-15. Estado: aceita.

**Contexto.** Um motor de 3 A e um sensor de 24 bits exigem testar a lógica sem hardware, e a troca da ESP32 pela Pico 2 mostrou que o microcontrolador pode mudar.
**Decisão.** Cinco camadas; `app` e `services` em C puro, sem Pico SDK; só `drivers_pico2` conhece o chip. Os mesmos `.c` compilam no firmware e nos testes de PC.
**Consequências.** Testes rápidos no PC; custo extra de interfaces `hal_*.h`; a camada de drivers não é coberta pelos testes de PC e precisa de medição na bancada.
