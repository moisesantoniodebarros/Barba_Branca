import csv
import argparse

ap = argparse.ArgumentParser()
ap.add_argument('--input', required=True)
ap.add_argument('--output', required=True)
args = ap.parse_args()

with open(args.input, 'r') as f_in, open(args.output, 'w') as f_out:
    reader = csv.DictReader(f_in)
    n = 0
    for row in reader:
        f_out.write(f"{row['fen']} ; eval 0 ;\n")
        n += 1
print(f'Gerado {args.output} com {n} FENs')