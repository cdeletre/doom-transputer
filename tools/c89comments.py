#!/usr/bin/env python3
"""Convertit les commentaires C++ (//) en commentaires C89 (/* */).

Respecte les chaines, les constantes caractere et les commentaires /* */
existants. Un "*/" a l'interieur d'un commentaire // est neutralise.
Usage : c89comments.py fichier.c [...]   (modifie les fichiers en place)
"""
import sys


def convert(src):
    out = []
    i, n = 0, len(src)
    while i < n:
        c = src[i]
        nxt = src[i + 1] if i + 1 < n else ''
        if c in '"\'':                      # chaine ou caractere
            q = c
            j = i + 1
            while j < n and src[j] != q:
                if src[j] == '\\':
                    j += 1
                elif src[j] == '\n':        # litteral non termine : on s'arrete
                    break
                j += 1
            out.append(src[i:j + 1])
            i = j + 1
        elif c == '/' and nxt == '*':       # commentaire C deja valide
            j = src.find('*/', i + 2)
            j = n if j < 0 else j + 2
            out.append(src[i:j])
            i = j
        elif c == '/' and nxt == '/':       # commentaire C++
            j = src.find('\n', i)
            j = n if j < 0 else j
            body = src[i + 2:j].rstrip()
            # continuation de ligne en fin de commentaire : rare, on la retire
            if body.endswith('\\'):
                body = body[:-1].rstrip()
            body = body.replace('*/', '* /').replace('/*', '/ *')
            out.append('/*' + body + ' */' if body else '/* */')
            i = j
        else:
            out.append(c)
            i += 1
    return ''.join(out)


if __name__ == '__main__':
    for path in sys.argv[1:]:
        with open(path, encoding='latin-1', newline='') as f:
            s = f.read()
        t = convert(s)
        if t != s:
            with open(path, 'w', encoding='latin-1', newline='') as f:
                f.write(t)
            print('converti :', path)
