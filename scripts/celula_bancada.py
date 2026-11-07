#!/usr/bin/env python3
"""
Registro da célula de carga pela USB (protocolo JSON v1 do firmware v0.6+), para os testes de bancada:

  T-01  zero e ruído:      python celula_bancada.py COM10 ruido --min 10
  T-02  pontos de massa:   python celula_bancada.py COM10 pontos --massas 0,2kg,5kg,10kg,20kg

A GUI precisa estar DESCONECTADA (a porta COM só abre em um programa por vez).
Depende de pyserial:  python -m pip install pyserial

Saídas (na pasta atual): CSV com as amostras e um resumo no terminal e em .txt.
Força usada: campo "f" das amostras (N, filtrada e já descontada a tara). Fundo de escala: capacidade do "hello".
"""
import argparse
import csv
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

    def messages(self, seconds):
        """Gera as mensagens JSON recebidas durante 'seconds' segundos."""
        end = time.monotonic() + seconds
        while time.monotonic() < end:
            self.heartbeat()
            line = self.src.readline()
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
    """Lista de (t_s, f_N, raw) das amostras 's' com força válida."""
    out = []
    for m in link.messages(seconds):
        if m.get("t") == "s" and m.get("f") is not None:
            out.append((time.monotonic() - t0, float(m["f"]), int(m.get("raw", 0))))
    return out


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
        f"amostras: {n} em {data[-1][0] - data[0][0]:.0f} s ({n / max(data[-1][0] - data[0][0], 1e-9):.1f} SPS)",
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
        w.writerow(["t_s", "forca_N", "bruto"])
        w.writerows([(f"{t:.4f}", f"{f:.4f}", r) for t, f, r in data])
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
    args = p.parse_args(argv)
    link = Link(open_port(args.porta))
    {"ruido": cmd_ruido, "pontos": cmd_pontos}[args.teste](link, args)


if __name__ == "__main__":
    main()
