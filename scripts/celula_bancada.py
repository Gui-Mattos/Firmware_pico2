#!/usr/bin/env python3
"""
Registro da célula de carga pela USB (protocolo JSON v1 do firmware v0.6+), para os testes de bancada:

  T-01  zero e ruído:      python celula_bancada.py COM10 ruido --min 10
  T-02  pontos de massa:   python celula_bancada.py COM10 pontos --massas 0,2kg,5kg,10kg,20kg
  T-02  célula de referência entre as garras (indicador digital):
                           python celula_bancada.py COM10 comparar --unidade kgf

No modo "comparar" o próprio script move o carro (jog) pelo teclado e registra pares (Pico x indicador) em qualquer
valor de força: não é preciso parar num valor exato. Teclas: + / - afastar / aproximar (segure para continuar),
[ ] velocidade, Enter registra um ponto, t tara, d desfaz o último ponto, q termina. Só no Windows (msvcrt).

A GUI precisa estar DESCONECTADA (a porta COM só abre em um programa por vez).
Depende de pyserial:  python -m pip install pyserial

Saídas (na pasta atual): CSV com as amostras e um resumo no terminal e em .txt.
Força usada: campo "f" das amostras (N, filtrada e já descontada a tara). Fundo de escala: capacidade do "hello".
"""
import argparse
import csv
import threading
import datetime as dt
import json
import math
import statistics as st
import sys
import time

G = 9.80665


def parse_mass_g(txt):
    t = txt.strip().lower().replace(",", ".")
    if t.endswith("kg"):
        return float(t[:-2]) * 1000.0
    if t.endswith("g"):
        return float(t[:-1])
    return float(t)


class Link:
    """Lê linhas JSON da Pico. 'source' é uma porta serial (pyserial) ou qualquer objeto com readline()/write()."""

    def __init__(self, source):
        self.src = source
        self.buf = b""
        self._lines = []
        self.hello = None
        self._last_hb = 0.0
        self._id = 0

    def send(self, obj):
        self._id += 1
        obj = dict(obj, id=self._id)
        self.src.write((json.dumps(obj, separators=(",", ":")) + "\n").encode())

    def heartbeat(self):
        now = time.monotonic()
        if now - self._last_hb >= 0.25:
            self._last_hb = now
            self.src.write(b'{"t":"hb"}\n')

    def readline(self):
        """Uma linha (bytes, sem garantia de '\\n' no fim). Lê a porta em BLOCOS: o readline() do pyserial lê um byte
        por chamada e, no Windows, não acompanha as ~93 linhas/s da Pico (e a Pico chegava a esperar pelo PC)."""
        if self._lines:
            return self._lines.pop(0)
        waiting = getattr(self.src, "in_waiting", None)
        if waiting is None:                       # fonte simples (testes): readline() próprio
            return self.src.readline()
        chunk = self.src.read(waiting or 1)       # bloqueia até 1 byte (timeout da porta) ou lê tudo o que chegou
        if not chunk:
            return b""
        self.buf += chunk
        *lines, self.buf = self.buf.split(b"\n")
        if len(self.buf) > 8192:
            self.buf = b""
        self._lines.extend(lines)
        return self._lines.pop(0) if self._lines else b""

    def messages(self, seconds):
        """Gera as mensagens JSON recebidas durante 'seconds' segundos."""
        end = time.monotonic() + seconds
        while time.monotonic() < end:
            self.heartbeat()
            line = self.readline()
            if not line:
                continue
            line = line.strip()
            if not line.startswith(b"{"):
                continue          # linha de log/CLI
            try:
                m = json.loads(line)
            except ValueError:
                continue
            if m.get("t") == "hello":
                self.hello = m
            yield m


def samples(link, seconds, t0):
    """Lista de (t_s, f_N, raw, seq) das amostras 's' com força válida."""
    out = []
    for m in link.messages(seconds):
        if m.get("t") == "s" and m.get("f") is not None:
            out.append((time.monotonic() - t0, float(m["f"]), int(m.get("raw", 0)), int(m.get("seq", -1))))
    return out


def lost_by_seq(data):
    """Amostras que a Pico numerou e não chegaram (saltos no 'seq')."""
    seqs = [d[3] for d in data if d[3] >= 0]
    return sum(max(b - a - 1, 0) for a, b in zip(seqs, seqs[1:]))


def fs_n(link):
    cap_g = (link.hello or {}).get("cap_g") or 36000
    return cap_g / 1000.0 * G


def open_port(name):
    try:
        import serial  # pyserial
    except ImportError:
        sys.exit("Falta o pyserial: python -m pip install pyserial")
    try:
        return serial.Serial(name, 115200, timeout=0.2)
    except serial.SerialException as e:
        sys.exit(f"Não abriu {name}: {e}\n(Feche a GUI e o monitor serial do VS Code.)")


def start(link):
    link.send({"t": "cmd", "c": "hello"})
    list(link.messages(1.5))
    if link.hello is None:
        sys.exit("A Pico não respondeu ao 'hello'. O firmware é v0.6.0 ou posterior?")
    print(f"Pico: {link.hello.get('fw')} · célula {link.hello.get('cap_g', 0) / 1000:g} kg · "
          f"{link.hello.get('sps')} SPS · fundo de escala {fs_n(link):.1f} N")


# ----------------------------------------------------------------------------------------------- T-01

def summary_noise(data, fs):
    f = [s[1] for s in data]
    raw = [s[2] for s in data]
    n = len(f)
    mean = st.fmean(f)
    sd = st.pstdev(f)
    minute = [s[1] for s in data if s[0] <= data[0][0] + 60]
    last = [s[1] for s in data if s[0] >= data[-1][0] - 60]
    drift = st.fmean(last) - st.fmean(minute)
    # inclinação por mínimos quadrados (N/min)
    ts = [s[0] / 60.0 for s in data]
    tm = st.fmean(ts)
    den = sum((t - tm) ** 2 for t in ts) or 1.0
    slope = sum((t - tm) * (y - mean) for t, y in zip(ts, f)) / den
    return [
        f"amostras: {n} em {data[-1][0] - data[0][0]:.0f} s ({n / max(data[-1][0] - data[0][0], 1e-9):.1f} SPS); "
        f"perdidas pelo seq: {lost_by_seq(data)}",
        f"média: {mean:+.4f} N ({mean / G * 1000:+.1f} gf)",
        f"desvio padrão (ruído): {sd:.4f} N ({sd / G * 1000:.2f} gf) = {sd / fs * 100:.4f} % do FE",
        f"pico a pico: {max(f) - min(f):.4f} N; bruto: desvio {st.pstdev(raw):.1f} contagens, p-p {max(raw) - min(raw)} contagens",
        f"deriva (último minuto - primeiro minuto): {drift:+.4f} N = {drift / fs * 100:+.4f} % do FE",
        f"tendência linear: {slope:+.5f} N/min",
    ]


def cmd_ruido(link, args):
    start(link)
    secs = args.min * 60.0
    print(f"T-01: registrando {args.min:g} min com a célula SEM carga e parada. Não encoste no aparelho...")
    t0 = time.monotonic()
    data = []
    while time.monotonic() - t0 < secs:
        data += samples(link, min(10.0, secs - (time.monotonic() - t0)), t0)
        print(f"\r  {time.monotonic() - t0:5.0f} s, {len(data)} amostras", end="", flush=True)
    print()
    if len(data) < 10:
        sys.exit("Quase nenhuma amostra com força válida: a célula está calibrada?")
    stamp = dt.datetime.now().strftime("%Y%m%d_%H%M")
    with open(f"T01_ruido_{stamp}.csv", "w", newline="") as fh:
        w = csv.writer(fh, delimiter=";")
        w.writerow(["t_s", "forca_N", "bruto", "seq"])
        w.writerows([(f"{t:.4f}", f"{f:.4f}", r, q) for t, f, r, q in data])
    lines = [f"T-01 zero e ruído · {dt.datetime.now():%d/%m/%Y %H:%M} · {link.hello.get('fw')}"] + summary_noise(data, fs_n(link))
    report(lines, f"T01_ruido_{stamp}.txt")


# ----------------------------------------------------------------------------------------------- T-02

def linfit(xs, ys):
    xm, ym = st.fmean(xs), st.fmean(ys)
    den = sum((x - xm) ** 2 for x in xs) or 1.0
    a = sum((x - xm) * (y - ym) for x, y in zip(xs, ys)) / den
    return a, ym - a * xm


def summary_points(rows, fs):
    xs = [r["ref_N"] for r in rows]
    ys = [r["media_N"] for r in rows]
    a, b = linfit(xs, ys)
    nonlin = max(abs(y - (a * x + b)) for x, y in zip(xs, ys))
    err = max(abs(y - x) for x, y in zip(xs, ys))
    hyst = 0.0
    for m in {r["massa_g"] for r in rows}:
        up = [r["media_N"] for r in rows if r["massa_g"] == m and r["sentido"] == "subida"]
        dn = [r["media_N"] for r in rows if r["massa_g"] == m and r["sentido"] == "descida"]
        if up and dn:
            hyst = max(hyst, abs(up[0] - dn[0]))
    out = ["massa (g) | sentido | referência (N) | medida (N) | erro (N) | erro (% FE) | desvio (N)"]
    for r in rows:
        e = r["media_N"] - r["ref_N"]
        out.append(f"{r['massa_g']:9.1f} | {r['sentido']:7} | {r['ref_N']:14.3f} | {r['media_N']:10.3f} | {e:+8.3f} | "
                   f"{e / fs * 100:+10.4f} | {r['desvio_N']:.4f}")
    out += [
        f"reta ajustada: medida = {a:.5f} x referência {b:+.4f} N (ganho ideal 1, desvio de ganho {(a - 1) * 100:+.3f} %)",
        f"maior erro absoluto: {err:.3f} N = {err / fs * 100:.3f} % do FE",
        f"não linearidade (maior distância à reta): {nonlin:.3f} N = {nonlin / fs * 100:.3f} % do FE",
        f"histerese (subida x descida, mesma massa): {hyst:.3f} N = {hyst / fs * 100:.3f} % do FE",
    ]
    return out


def cmd_pontos(link, args):
    start(link)
    masses = [parse_mass_g(m) for m in args.massas.split(",") if m.strip()]
    seq = [(m, "subida") for m in masses] + [(m, "descida") for m in reversed(masses[:-1])]
    print("T-02: para cada passo, coloque a massa indicada, espere parar de balançar e aperte Enter.")
    print("      (Comece sem carga e faça a tara pela GUI ou pelo comando 'tare' antes, se quiser zerar.)")
    rows = []
    t0 = time.monotonic()
    for mass, way in seq:
        input(f"\n  -> {mass:g} g ({way}). Enter para medir...")
        list(link.messages(args.espera))           # descarta o assentamento
        data = samples(link, args.medir, t0)
        if len(data) < 5:
            print("     poucas amostras válidas; repita este ponto")
            continue
        f = [d[1] for d in data]
        rows.append({"massa_g": mass, "sentido": way, "ref_N": mass / 1000.0 * G,
                     "media_N": st.fmean(f), "desvio_N": st.pstdev(f), "n": len(f)})
        print(f"     {st.fmean(f):.3f} N (desvio {st.pstdev(f):.4f} N, {len(f)} amostras); "
              f"esperado {mass / 1000.0 * G:.3f} N")
    if len(rows) < 2:
        sys.exit("Pontos insuficientes.")
    stamp = dt.datetime.now().strftime("%Y%m%d_%H%M")
    with open(f"T02_pontos_{stamp}.csv", "w", newline="") as fh:
        w = csv.DictWriter(fh, fieldnames=list(rows[0].keys()), delimiter=";")
        w.writeheader()
        w.writerows(rows)
    lines = [f"T-02 pontos de massa · {dt.datetime.now():%d/%m/%Y %H:%M} · {link.hello.get('fw')}"] + summary_points(rows, fs_n(link))
    report(lines, f"T02_pontos_{stamp}.txt")


# ----------------------------------------------------------------------------------------------- T-02 por comparação

class Reader(threading.Thread):
    """Lê a porta o tempo todo (a Pico manda ~93 amostras/s) e guarda a última força, o estado e as recusas."""

    def __init__(self, link):
        super().__init__(daemon=True)
        self.link = link
        self.lock = threading.Lock()
        self.buf = []            # (t, f) recentes
        self.f = None
        self.state = None
        self.moving = False
        self.refusals = []
        self.run_flag = True

    def run(self):
        while self.run_flag:
            line = self.link.readline()
            if not line or not line.strip().startswith(b"{"):
                continue
            try:
                m = json.loads(line)
            except ValueError:
                continue
            t = m.get("t")
            now = time.monotonic()
            with self.lock:
                if t == "s" and m.get("f") is not None:
                    self.f = float(m["f"])
                    self.buf.append((now, self.f))
                    if len(self.buf) > 2000:
                        del self.buf[:1000]
                elif t == "st":
                    self.state = m.get("state")
                    self.moving = bool(m.get("mv"))
                elif t == "ack" and not m.get("ok"):
                    self.refusals.append(f"{m.get('c')}: {m.get('why')}")
                elif t == "hello":
                    self.link.hello = m

    def mean_since(self, t0):
        with self.lock:
            f = [x for (t, x) in self.buf if t >= t0]
        return (st.fmean(f), st.pstdev(f), len(f)) if f else (None, None, 0)

    def pop_refusals(self):
        with self.lock:
            r, self.refusals = self.refusals, []
        return r


STATES = {0: "INICIALIZAÇÃO", 1: "NÃO REFERENCIADO", 2: "REFERENCIANDO", 3: "PRONTO", 4: "FIXANDO", 5: "ENSAIO",
          6: "CONCLUÍDO", 7: "RETORNO", 8: "FALHA"}
SPEEDS = [1, 2, 5, 10, 20, 50]          # mm/min (o firmware aceita 1 a 300 em PRONTO)


def parse_ref(txt, unit):
    """Valor do indicador: '12,34', '12.34kgf', '121N' -> N."""
    t = txt.strip().lower().replace(",", ".").replace(" ", "")
    if t.endswith("kgf"):
        return float(t[:-3]) * G
    if t.endswith("n"):
        return float(t[:-1])
    if t.endswith("kg"):
        return float(t[:-2]) * G
    v = float(t)
    return v * G if unit == "kgf" else v


def summary_compare(rows, fs):
    xs = [r["ref_N"] for r in rows]
    ys = [r["pico_N"] for r in rows]
    a, b = linfit(xs, ys) if len(rows) >= 2 else (1.0, 0.0)
    out = ["ponto | sentido | indicador (N) | Pico (N) | erro (N) | erro (% FE) | erro (% leitura) | desvio Pico (N)"]
    worst_read = 0.0
    for i, r in enumerate(rows, 1):
        e = r["pico_N"] - r["ref_N"]
        pr = e / r["ref_N"] * 100 if abs(r["ref_N"]) > 0.5 else None
        if pr is not None and abs(r["ref_N"]) >= 0.1 * fs:
            worst_read = max(worst_read, abs(pr))
        pr_txt = f"{pr:+16.3f}" if pr is not None else f"{'—':>16}"
        out.append(f"{i:5d} | {r['sentido']:7} | {r['ref_N']:13.3f} | {r['pico_N']:8.3f} | {e:+8.3f} | {e / fs * 100:+11.4f} | "
                   f"{pr_txt} | {r['desvio_N']:.4f}")
    err = max(abs(y - x) for x, y in zip(xs, ys))
    nonlin = max(abs(y - (a * x + b)) for x, y in zip(xs, ys))
    out += [
        f"reta ajustada: Pico = {a:.5f} x indicador {b:+.4f} N (desvio de ganho {(a - 1) * 100:+.3f} %)",
        f"maior erro absoluto: {err:.3f} N = {err / fs * 100:.3f} % do FE",
        f"maior erro em % da leitura (pontos acima de 10 % do FE): {worst_read:.3f} %",
        f"não linearidade (maior distância à reta): {nonlin:.3f} N = {nonlin / fs * 100:.3f} % do FE",
    ]
    up = [(r["ref_N"], r["pico_N"] - r["ref_N"]) for r in rows if r["sentido"] == "subida"]
    dn = [(r["ref_N"], r["pico_N"] - r["ref_N"]) for r in rows if r["sentido"] == "descida"]
    if len(up) >= 2 and len(dn) >= 2:
        au, bu = linfit([x for x, _ in up], [e for _, e in up])
        ad, bd = linfit([x for x, _ in dn], [e for _, e in dn])
        lo = max(min(x for x, _ in up), min(x for x, _ in dn))
        hi = min(max(x for x, _ in up), max(x for x, _ in dn))
        if hi > lo:
            h = max(abs((au - ad) * x + (bu - bd)) for x in (lo, hi))
            out.append(f"histerese estimada (retas do erro na subida x descida, de {lo:.0f} a {hi:.0f} N): "
                       f"{h:.3f} N = {h / fs * 100:.3f} % do FE")
    out.append("Obs.: o erro inclui o do indicador de referência; informe a classe/certificado dele no relatório.")
    return out


def cmd_comparar(link, args, keys=None, ask=input, clock=time.monotonic):
    if keys is None:
        try:
            import msvcrt  # Windows
        except ImportError:
            sys.exit("O modo 'comparar' usa o teclado do Windows (msvcrt).")
        keys = msvcrt
    start(link)
    fs = fs_n(link)
    fmax = parse_mass_g(args.fmax) / 1000.0 * G
    rd = Reader(link)
    rd.start()
    speed_i = SPEEDS.index(args.vel) if args.vel in SPEEDS else 1
    rows = []
    jog_dir, jog_until, last_renew, last_hb, last_print, last_warn = 0, 0.0, 0.0, 0.0, 0.0, 0.0
    prev_ref = None
    print(f"Limite de força do jog: {fmax:.1f} N ({fmax / G:.2f} kgf). A Pico entra em sobrecarga em {fs * 5 / 6:.0f} N.")
    print("Teclas: + afastar | - aproximar | [ ] velocidade | Enter registrar | t tara | d desfaz | q terminar")

    def stop():
        nonlocal jog_dir
        if jog_dir != 0:
            link.send({"t": "cmd", "c": "jog_stop"})
        jog_dir = 0

    try:
        while True:
            now = clock()
            if now - last_hb >= 0.25:
                last_hb = now
                link.src.write(b'{"t":"hb"}\n')
            f = rd.f
            # segurança: passou do limite afastando -> para
            if jog_dir > 0 and f is not None and f > fmax:
                stop()
                print(f"\n  limite de {fmax:.1f} N atingido: jog parado. Só '-' (aproximar) a partir daqui.")
            if jog_dir != 0:
                if now >= jog_until:
                    stop()
                elif now - last_renew >= 0.15:     # homem-morto da Pico: renovar a cada <500 ms
                    last_renew = now
                    link.send({"t": "cmd", "c": "jog", "dir": jog_dir, "v": SPEEDS[speed_i]})
            for r in rd.pop_refusals():
                print(f"\n  a Pico recusou {r}")
            if now - last_print >= 0.2:
                last_print = now
                fs_txt = "—" if f is None else f"{f:9.3f} N ({f / G:7.3f} kgf)"
                stt = STATES.get(rd.state, "?")
                print(f"\r  F = {fs_txt} | {SPEEDS[speed_i]:>2} mm/min | {stt:<16} | pontos: {len(rows)}   ",
                      end="", flush=True)
            if not keys.kbhit():
                time.sleep(0.01)
                continue
            k = keys.getwch()
            if k in ("\x00", "\xe0"):          # setas
                k2 = keys.getwch()
                k = {"M": "+", "K": "-", "H": "]", "P": "["}.get(k2, "")
            if k in ("+", "="):
                if f is not None and f > fmax:
                    if clock() - last_warn > 2.0:
                        last_warn = clock()
                        print("\n  acima do limite: só aproximar ('-').")
                    continue
                if jog_dir != 1:
                    stop()
                    jog_dir = 1
                    last_renew = 0.0
                jog_until = clock() + args.pulso
            elif k in ("-", "_"):
                if jog_dir != -1:
                    stop()
                    jog_dir = -1
                    last_renew = 0.0
                jog_until = clock() + args.pulso
            elif k == "]":
                speed_i = min(speed_i + 1, len(SPEEDS) - 1)
            elif k == "[":
                speed_i = max(speed_i - 1, 0)
            elif k in ("t", "T"):
                stop()
                link.send({"t": "cmd", "c": "tare"})
                print("\n  tara enviada (só com as garras abertas e o carro parado; senão a Pico recusa).")
            elif k in ("d", "D") and rows:
                rows.pop()
                prev_ref = rows[-1]["ref_N"] if rows else None
                print("\n  último ponto descartado.")
            elif k in ("\r", "\n"):
                stop()
                print(f"\n  carro parado; esperando {args.espera:g} s e medindo {args.medir:g} s... não toque no aparelho.")
                t_wait = clock() + args.espera
                while clock() < t_wait:
                    link.src.write(b'{"t":"hb"}\n')
                    time.sleep(0.25)
                t0 = time.monotonic()
                time.sleep(args.medir)
                mean, sd, n = rd.mean_since(t0)
                if n < 5:
                    print("  poucas amostras válidas; ponto não registrado.")
                    continue
                txt = ask(f"  Pico: {mean:.3f} N ({mean / G:.4f} kgf). Valor do indicador [{args.unidade}] (vazio cancela): ")
                if not txt.strip():
                    print("  ponto cancelado.")
                    continue
                try:
                    ref = parse_ref(txt, args.unidade)
                except ValueError:
                    print("  valor não entendido; ponto cancelado. Exemplos: 12,34  ou  12.34kgf  ou  121N")
                    continue
                way = "subida" if prev_ref is None or ref >= prev_ref else "descida"
                prev_ref = ref
                rows.append({"ref_N": ref, "pico_N": mean, "desvio_N": sd, "n": n, "sentido": way})
                print(f"  ponto {len(rows)}: indicador {ref:.3f} N, Pico {mean:.3f} N, erro {mean - ref:+.3f} N ({way})")
            elif k in ("q", "Q"):
                stop()
                break
    finally:
        stop()
        rd.run_flag = False
    print()
    if len(rows) < 2:
        sys.exit("Menos de 2 pontos: nada a resumir.")
    stamp = dt.datetime.now().strftime("%Y%m%d_%H%M")
    with open(f"T02_comparacao_{stamp}.csv", "w", newline="") as fh:
        w = csv.DictWriter(fh, fieldnames=list(rows[0].keys()), delimiter=";")
        w.writeheader()
        w.writerows(rows)
    lines = [f"T-02 comparação com célula de referência · {dt.datetime.now():%d/%m/%Y %H:%M} · {link.hello.get('fw')}",
             f"fundo de escala da Pico: {fs:.1f} N; indicador lido em {args.unidade}"] + summary_compare(rows, fs)
    report(lines, f"T02_comparacao_{stamp}.txt")


def report(lines, path):
    print("\n" + "\n".join(lines))
    with open(path, "w", encoding="utf-8") as fh:
        fh.write("\n".join(lines) + "\n")
    print(f"\nResumo gravado em {path} (amostras no .csv de mesmo nome).")


def main(argv=None):
    p = argparse.ArgumentParser(description="Registro da célula de carga (T-01, T-02) pela USB da Pico 2.")
    p.add_argument("porta", help="porta da Pico, ex.: COM10")
    sub = p.add_subparsers(dest="teste", required=True)
    r = sub.add_parser("ruido", help="T-01: zero e ruído sem carga")
    r.add_argument("--min", type=float, default=10.0, help="duração em minutos (padrão 10)")
    q = sub.add_parser("pontos", help="T-02: massas conhecidas, subida e descida")
    q.add_argument("--massas", required=True, help="lista em ordem crescente, ex.: 0,2kg,5kg,10kg,20kg")
    q.add_argument("--espera", type=float, default=3.0, help="segundos de assentamento antes de medir (padrão 3)")
    q.add_argument("--medir", type=float, default=5.0, help="segundos de medição por ponto (padrão 5)")
    c = sub.add_parser("comparar", help="T-02: célula de referência entre as garras, jog pelo teclado")
    c.add_argument("--unidade", choices=["kgf", "N"], default="kgf", help="unidade do indicador (padrão kgf)")
    c.add_argument("--fmax", default="25kg", help="o jog para ao passar desta força (padrão 25kg = 245 N)")
    c.add_argument("--vel", type=int, default=2, help="velocidade inicial do jog em mm/min (1, 2, 5, 10, 20, 50)")
    c.add_argument("--pulso", type=float, default=0.3, help="cada toque move por este tempo (s); segurar a tecla continua")
    c.add_argument("--espera", type=float, default=2.0, help="segundos parado antes de medir (padrão 2)")
    c.add_argument("--medir", type=float, default=3.0, help="segundos de medição por ponto (padrão 3)")
    args = p.parse_args(argv)
    link = Link(open_port(args.porta))
    {"ruido": cmd_ruido, "pontos": cmd_pontos, "comparar": cmd_comparar}[args.teste](link, args)


if __name__ == "__main__":
    main()
