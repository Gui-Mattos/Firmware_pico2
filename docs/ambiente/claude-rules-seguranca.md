---
paths:
  - "src/services/**"
  - "src/app/**"
  - "src/drivers_pico2/**"
  - "src/board/**"
  - "src/config/**"
---
# Regras de segurança do firmware (valem ao editar estes arquivos)

- Falha crítica: parar os pulsos na hora e **não mexer na válvula das garras** (decisão do usuário). A válvula só muda por comando explícito do operador ou pelas ações da máquina de estados.
- Hardware da válvula: energizada = garras fechadas; sem energia = abertas. No reset a GPIO fica em nível baixo (pull-down externo).
- Hardware do ENA do DM542: ativo em alto, pull-up externo; no reset o driver fica habilitado e sem pulsos.
- Stepping A2 (errata RP2350-E9): nunca confiar no pull-down interno; entradas com pull-up interno ou pull-down externo de 8,2 kOhm ou menos.
- Estados e comandos têm os mesmos valores numéricos dos códigos Modbus aprovados. Não renumerar.
- Toda mudança de limite (sobrecarga, ruptura, curso, jog) exige plano e revisão humana, com o valor e o motivo no commit.
- Não afirmar que algo "funciona na máquina": só que passou nos testes de PC. Medição na bancada é do usuário.
