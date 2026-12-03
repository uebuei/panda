# genera src/assets_gen.h con tutti i file incorporati nell'eseguibile (niente cartelle da copiare)
# uso: python3 tools/embed.py   (dalla cartella principale del progetto)
import os, sys
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
A = os.path.join(ROOT, 'assets')
files = ['panda.vm', 'sebeto.vm', 'ape.vm', 'matiz.vm', 'tuk.vm', 'rainbow.vm', 'LilitaOne.ttf', 'Nunito.ttf']
EM = ['1f344', '2b50', '1f422', '1f34c', '1f309', '1f998', '1fabd', '1f3c6', '1f4a5', '1f3c1', '1f3af', '1f4f1', '1f3ae', '1f4a8', '1f6e1', '1f381']
paths = [(f, os.path.join(A, f)) for f in files] + [('e_' + e + '.png', os.path.join(A, 'emoji', e + '.png')) for e in EM]
paths.append(('pad.html', os.path.join(ROOT, 'src', 'pad.html')))
out = ['// generato da tools/embed.py: non modificare', '#pragma once']
names = []
for i, (name, p) in enumerate(paths):
    b = open(p, 'rb').read()
    out.append('static const unsigned char A_%d[%d] = {' % (i, len(b) + 1))
    for k in range(0, len(b), 48): out.append(','.join(str(x) for x in b[k:k + 48]) + ',')
    out.append('0};')
    names.append((name, i, len(b)))
out.append('typedef struct { const char *name; const unsigned char *data; int len; } EmbeddedAsset;')
out.append('static const EmbeddedAsset EMBEDDED[] = {')
for name, i, n in names: out.append('  { "%s", A_%d, %d },' % (name, i, n))
out.append('  { 0, 0, 0 } };')
open(os.path.join(ROOT, 'src', 'assets_gen.h'), 'w').write('\n'.join(out) + '\n')
print('assets_gen.h:', sum(n for _, _, n in names) // 1024, 'KB in', len(names), 'file')
