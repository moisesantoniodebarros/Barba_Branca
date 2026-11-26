import sys

path = sys.argv[1]
total = 0
lances_2_9 = 0
unicas_2_9 = set()

with open(path, "r", encoding="utf-8", errors="ignore") as f:
    for line in f:
        line = line.strip()
        if not line or ";" not in line:
            continue
        fields = line.split(";")[0].strip().split()
        if len(fields) < 6:
            continue
        total += 1
        try:
            fullmove = int(fields[5])
        except ValueError:
            continue
        if 2 <= fullmove <= 9:
            lances_2_9 += 1
            unicas_2_9.add(" ".join(fields[:4]))

print(f"Total de linhas: {total:,}")
print(f"Posições do 2º ao 9º lance: {lances_2_9:,} ({100*lances_2_9/max(1,total):.2f}%)")
print(f"Posições ÚNICAS (2º ao 9º lance): {len(unicas_2_9):,}")