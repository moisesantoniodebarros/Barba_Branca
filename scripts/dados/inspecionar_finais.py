zeros = 0
quase_zero = []
acima_1200 = []
neg_ou_pos = []

with open("dataset_Finais_6.5M.epd", "r", encoding="utf-8", errors="ignore") as f:
    for line in f:
        line = line.strip()
        if ";" not in line:
            continue
        try:
            ev = int(line.split(";")[1].split()[1])
        except Exception:
            continue
        if ev == 0:
            zeros += 1
        elif abs(ev) < 100:
            if len(quase_zero) < 10:
                quase_zero.append(line)
        elif abs(ev) > 1200:
            if len(acima_1200) < 10:
                acima_1200.append(line)

print(f"Exatamente eval == 0: {zeros:,}")
print("\nExemplos 0 < |eval| < 100:")
for l in quase_zero:
    print(" ", l)
print("\nExemplos |eval| > 1200:")
for l in acima_1200:
    print(" ", l)