# tdis — désassembleur transputer minimal

`python3 tdis.py fichier [début] [fin]` : désassemble le code T800 (instructions directes, `pfix`/`nfix`,
opérations indirectes `opr`, y compris FPU) de l'octet `début` (0x74 par défaut) à `fin`.
Utilisé pour `NCMCTRLM.CEX` (en-tête TDS de 0x50 octets : `python3 tdis.py NCMCTRLM.CEX 0x50`) et les pilotes GDS-II.
Pas d'analyse de flot : les données intercalées sont désassemblées comme du code.
