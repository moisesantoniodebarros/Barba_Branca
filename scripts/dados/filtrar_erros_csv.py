import csv
import argparse

ap = argparse.ArgumentParser()
ap.add_argument('--input', required=True)
ap.add_argument('--output', required=True)
ap.add_argument('--limite-erro', type=float, default=200.0)
args = ap.parse_args()

with open(args.input, 'r') as f_in, open(args.output, 'w', newline='') as f_out:
    reader = csv.DictReader(f_in)
    writer = csv.DictWriter(f_out, fieldnames=reader.fieldnames)
    writer.writeheader()
    n = 0
    for row in reader:
        if abs(float(row['erro'])) < args.limite_erro:
            continue
        writer.writerow(row)
        n += 1
print(f'Filtrado: {n} posições com |erro| >= {args.limite_erro} cp -> {args.output}')